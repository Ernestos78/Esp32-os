// SPDX-License-Identifier: GPL-3.0-or-later
#include "portal.h"
#include "webserver.h"
#include "config.h"
#include "webguard.h"
#include "ota_auth.h"
#include "b64.h"
#include "net.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string>
#include <map>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "portal";
static SemaphoreHandle_t s_msgMux = NULL;   /* gWhy is set by /save and read by / concurrently */
static auth_lock_t s_portalAuthLock;

static std::string htmlEsc(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o.push_back(c);
  }
  return o;
}

static std::string urlDec(const std::string &s) {
  auto hexv = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o.push_back(' ');
    else if (s[i] == '%' && i + 2 < s.size() && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) {
      int v = (hexv(s[i + 1]) << 4) | hexv(s[i + 2]);
      if (v != 0) o.push_back((char)v);   /* %00 must not truncate a stored string */
      i += 2;
    } else o.push_back(s[i]);
  }
  return o;
}

static std::map<std::string, std::string> parseForm(const std::string &body) {
  std::map<std::string, std::string> m;
  size_t i = 0;
  while (i < body.size()) {
    size_t amp = body.find('&', i);
    if (amp == std::string::npos) amp = body.size();
    std::string kv = body.substr(i, amp - i);
    size_t eq = kv.find('=');
    if (eq != std::string::npos) m[urlDec(kv.substr(0, eq))] = urlDec(kv.substr(eq + 1));
    i = amp + 1;
  }
  return m;
}

static std::string gWhy, gNets;

static void dnsTask(void *) {
  int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s < 0) { vTaskDelete(nullptr); return; }
  sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(53);
  addr.sin_addr.s_addr = INADDR_ANY;
  if (bind(s, (sockaddr *)&addr, sizeof(addr)) != 0) {
    close(s);
    vTaskDelete(nullptr);
    return;
  }

  static uint8_t buf[512];
  for (;;) {
    sockaddr_in cli = {};
    socklen_t clen = sizeof(cli);
    int n = recvfrom(s, buf, sizeof(buf) - 16, 0, (sockaddr *)&cli, &clen);
    if (n < 0) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
    if (n < 12) continue;
    buf[2] = 0x81;
    buf[3] = 0x80;
    buf[6] = 0;
    buf[7] = 1;
    /* no authority/additional records, whatever the query claimed */
    buf[8] = buf[9] = buf[10] = buf[11] = 0;
    int qend = 12;
    bool valid = true;
    while (qend < n) {
      uint8_t lbl = buf[qend];
      if (lbl == 0) { qend++; break; }
      if (lbl >= 64 || qend + 1 + lbl >= n) { valid = false; break; }
      qend += 1 + lbl;
    }
    qend += 4;
    if (!valid || qend > n || qend + 16 > (int)sizeof(buf)) continue;
    uint8_t ans[16] = {0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x04, 192, 168, 4, 1};
    memcpy(buf + qend, ans, 16);
    sendto(s, buf, qend + 16, 0, (sockaddr *)&cli, clen);
  }
}

static bool portal_auth_ok(httpd_req_t *r) {
  char user[CFG_STR_MAX] = {0};
  char pin[CFG_STR_MAX] = {0};
  const bool userRead = config_get_str("webuser", user, sizeof(user), "");
  const bool pinRead = config_get_str("webpin", pin, sizeof(pin), "");
  if (!userRead || !pinRead) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_sendstr(r, "Configurarea nu poate fi citita");
    return false;
  }
  if (!panel_login_valid(user, pin)) return true;
  if (auth_lock_active(s_portalAuthLock, esp_timer_get_time() / 1000)) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_sendstr(r, "Prea multe incercari; incearca peste 30 de secunde.");
    return false;
  }
  const std::string plain = std::string(user) + ":" + pin;
  const std::string expected = b64::encode<std::string>(
      (const uint8_t *)plain.data(), plain.size());
  char hdr[512] = {0};
  const bool ok = httpd_req_get_hdr_value_str(r, "Authorization", hdr, sizeof hdr) == ESP_OK &&
                  strncmp(hdr, "Basic ", 6) == 0 && secure_equals(hdr + 6, expected.c_str());
  if (!ok) {
    if (hdr[0] != '\0')
      auth_lock_fail(s_portalAuthLock, esp_timer_get_time() / 1000, 8, 10 * 60 * 1000LL, 30 * 1000LL);
    httpd_resp_set_status(r, "401 Unauthorized");
    httpd_resp_set_hdr(r, "WWW-Authenticate", "Basic realm=\"Deskbot Setup\"");
    httpd_resp_set_type(r, "text/plain; charset=utf-8");
    httpd_resp_sendstr(r, "Autentificare necesara");
    return false;
  }
  auth_lock_reset(s_portalAuthLock);
  return true;
}

static esp_err_t onRoot(httpd_req_t *r) {
  /* "/" opened under a foreign name (captive DNS): move to the IP, otherwise
     the Host check in onSave would refuse the form with 403. */
  char host[128] = {0};
  esp_err_t he = httpd_req_get_hdr_value_str(r, "Host", host, sizeof host);
  if (he == ESP_ERR_HTTPD_RESULT_TRUNC || (he == ESP_OK && !host_allowed(host))) {
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    return httpd_resp_send(r, "", 0);
  }
  if (!portal_auth_ok(r)) return ESP_OK;
  deskbot_cfg_t pcfg;
  config_load(&pcfg);
  char webuser[CFG_STR_MAX] = {0};
  char webpin[CFG_STR_MAX] = {0};
  config_get_str("webuser", webuser, sizeof(webuser), "");
  config_get_str("webpin", webpin, sizeof(webpin), "");
  std::string why;
  if (s_msgMux) xSemaphoreTake(s_msgMux, portMAX_DELAY);
  why = gWhy;
  if (s_msgMux) xSemaphoreGive(s_msgMux);
  std::string h =
    "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Deskbot</title>"
    "<style>body{background:#0e1114;color:#eceff3;font:16px system-ui;margin:0;padding:20px;max-width:480px;margin:auto}"
    "input,select,button{width:100%;box-sizing:border-box;font:inherit;padding:12px;margin:4px 0 12px;border-radius:12px;border:1px solid #262c33;background:#171b20;color:#eceff3}"
    "button{background:#4cc2a1;color:#06201a;font-weight:600;border:0}label{font-size:13px;color:#8b95a1}</style>"
    "<h2>Deskbot ESP-IDF Setup</h2>";
  if (!why.empty()) {
    h += "<p style='background:#3a1d1d;border-radius:12px;padding:12px'>" + htmlEsc(why) + "</p>";
  }
  h += "<form method=post action=/save>"
       "<label>WiFi (2.4 GHz)</label><input name=ssid list=n value=\"" + htmlEsc(pcfg.ssid) + "\"><datalist id=n>" + gNets + "</datalist>"
       "<label>Parola WiFi (" + std::string(pcfg.pass[0] ? "salvata: gol = pastreaza" : "NESALVATA") + ")</label><input name=pass type=password>"
       "<label>Utilizator panou</label><input name=webuser value=\"" + htmlEsc(webuser) + "\" maxlength=63 autocomplete=username placeholder='ex: deskbot'>"
       "<label>Parola panou (minim 8 caractere)</label><input name=webpin type=password maxlength=127 autocomplete=new-password>"
       "<p style='font-size:12px;color:#8b95a1'>La prima configurare utilizatorul si parola sunt obligatorii. Gol = pastreaza credențialele salvate; pentru schimbare completeaza ambele campuri.</p>"
       "<label>Cheie Groq (" + std::string(pcfg.groq_key[0] ? "salvata; - sterge" : "lipsa") + ")</label><input name=groq type=password placeholder='gsk_...'>"
       "<label>Cheie Gemini rezerva (" + std::string(pcfg.gemini_key[0] ? "salvata; - sterge" : "lipsa") + ")</label><input name=gemini type=password placeholder='AIza...'>"
       "<label>Activare microfon</label><select name=wake>"
       "<option value=0" + std::string(pcfg.wake == 0 ? " selected" : "") + ">Wake word \"Hi ESP\"</option>"
       "<option value=1" + std::string(pcfg.wake == 1 ? " selected" : "") + ">Buton BOOT (economiseste limita)</option>"
       "<option value=2" + std::string(pcfg.wake == 2 ? " selected" : "") + ">Mereu ascult</option></select>"
       "<label>MAC PC pentru Wake-on-LAN (optional)</label><input name=mac value=\"" + htmlEsc(pcfg.mac) + "\" placeholder='aa:bb:cc:dd:ee:ff'>"
       "<details><summary>Hardware / Pini (avansat)</summary>"
       "<label>Tip OLED</label><select name=sh1106><option value=0" + std::string(pcfg.sh1106 ? "" : " selected") + ">SSD1306</option><option value=1" + std::string(pcfg.sh1106 ? " selected" : "") + ">SH1106</option></select>"
       "<label>Camera rasturnata</label><select name=mirror><option value=0" + std::string(pcfg.mirror ? "" : " selected") + ">Nu</option><option value=1" + std::string(pcfg.mirror ? " selected" : "") + ">Da</option></select>"
       "<label>OLED SDA</label><input name=sda value=" + std::to_string(pcfg.sda) + ">"
       "<label>OLED SCL</label><input name=scl value=" + std::to_string(pcfg.scl) + ">"
       "<label>Mic SCK</label><input name=sck value=" + std::to_string(pcfg.sck) + ">"
       "<label>Mic WS</label><input name=ws value=" + std::to_string(pcfg.ws) + ">"
       "<label>Mic SD</label><input name=sd value=" + std::to_string(pcfg.sd) + ">"
       "<label>Pini LOW (masa suplimentara)</label><input name=lowpins value=\"" + htmlEsc(pcfg.low_pins) + "\">"
       "<label>Pini HIGH (3.3V suplimentar)</label><input name=highpins value=\"" + htmlEsc(pcfg.high_pins) + "\">"
       "<label>Camera (XCLK,SDA,SCL,D0..D7,VS,HR,PCLK)</label><input name=campins value=\"" + htmlEsc(pcfg.cam_pins) + "\">"
       "</details><button>Salveaza si testeaza WiFi</button></form><p style='font-size:12px;color:#8b95a1'>Dupa conectare, serverul web ramane activ permanent pe <code>http://&lt;IP&gt;</code> si <code>http://deskbot.local</code>. Licenta GNU GPL v3.0.</p>";
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_send(r, h.c_str(), h.size());
  return ESP_OK;
}

static esp_err_t onSave(httpd_req_t *r) {
  /* the portal lives on an open AP: refuse a POST that a browser sent from
     another origin (a visited website could otherwise rewrite our WiFi) */
  {
    char site[16] = {0}, origin[128] = {0}, host[128] = {0};
    esp_err_t se = httpd_req_get_hdr_value_str(r, "Sec-Fetch-Site", site, sizeof site);
    bool cross = (se == ESP_ERR_HTTPD_RESULT_TRUNC) ||
                 (se == ESP_OK && strcmp(site, "cross-site") == 0);
    esp_err_t he = httpd_req_get_hdr_value_str(r, "Host", host, sizeof host);
    /* the portal AP is open: a DNS-rebinding Host must not rewrite our WiFi */
    if (he == ESP_ERR_HTTPD_RESULT_TRUNC || (he == ESP_OK && !host_allowed(host))) cross = true;
    esp_err_t oe = httpd_req_get_hdr_value_str(r, "Origin", origin, sizeof origin);
    if (oe == ESP_ERR_HTTPD_RESULT_TRUNC) cross = true;
    else if (oe == ESP_OK) cross = cross || !origin_host_ok(origin, host);
    if (cross) {
      httpd_resp_set_status(r, "403 Forbidden");
      httpd_resp_set_type(r, "text/plain");
      httpd_resp_sendstr(r, "Cerere din alta origine refuzata.");
      return ESP_OK;
    }
  }
  if (!portal_auth_ok(r)) return ESP_OK;
  if (r->content_len <= 0 || r->content_len > 8192) {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid body");
    return ESP_FAIL;
  }
  std::string body(r->content_len, '\0');
  const size_t want = body.size();
  size_t got = 0;
  int timeouts = 0;
  while (got < want) {
    int n = httpd_req_recv(r, &body[got], want - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) {
      if (++timeouts > 3) break;      /* a stalled client must not pin the portal */
      continue;
    }
    if (n <= 0) break;
    timeouts = 0;
    got += (size_t)n;
  }
  if (got != want) {
    /* never persist a half-received body: it would save a truncated SSID/key */
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "incomplete body");
    return ESP_FAIL;
  }
  auto f = parseForm(body);

  char oldWebUser[CFG_STR_MAX] = {0};
  char oldWebPin[CFG_STR_MAX] = {0};
  config_get_str("webuser", oldWebUser, sizeof(oldWebUser), "");
  config_get_str("webpin", oldWebPin, sizeof(oldWebPin), "");
  const bool hasOldWebAuth = oldWebUser[0] && oldWebPin[0];
  const bool webUserProvided = f.count("webuser") != 0;
  const bool webPinProvided = f.count("webpin") != 0;
  const std::string newWebUser = webUserProvided ? f["webuser"] : oldWebUser;
  const std::string newWebPin = webPinProvided ? f["webpin"] : "";
  const bool webAuthChanged = (webUserProvided && newWebUser != oldWebUser) ||
                              (webPinProvided && !newWebPin.empty());
  if (!hasOldWebAuth && !webAuthChanged) {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Credențialele panoului sunt obligatorii");
    return ESP_FAIL;
  }
  if (webAuthChanged && (!webUserProvided || !webPinProvided ||
                         !panel_credentials_valid(newWebUser.c_str(), newWebPin.c_str()))) {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Utilizator sau parola panoului invalida");
    return ESP_FAIL;
  }

  /* Batch NVS: o singură transacție pentru toate setările portalului.
     Cap each value to its NVS field (see webserver.cpp /save): an over-long
     pasted SSID or key must not be stored and later dropped on reboot. */
  auto cap = [](const std::string &s, size_t n) { return s.size() > n ? s.substr(0, n) : s; };
  if (!config_begin_batch()) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "text/plain");
    httpd_resp_sendstr(r, "altă salvare NVS în curs; reîncearcă");
    return ESP_OK;
  }
  auto saveKeyBatch = [&](const char *k, const std::string &v) {
    if (v == "-") config_erase_key(k);
    else if (!v.empty()) config_set_str_batch(k, v.c_str());
  };
  if (!f["ssid"].empty()) config_set_str_batch("ssid", cap(f["ssid"], 31).c_str());
  if (!f["pass"].empty()) config_set_str_batch("pass", cap(f["pass"], 63).c_str());
  saveKeyBatch("groqkey", cap(f["groq"], CFG_STR_MAX - 1));
  saveKeyBatch("geminikey", cap(f["gemini"], CFG_STR_MAX - 1));
  if (f.count("mac")) {
    if (f["mac"].empty() || f["mac"] == "-") config_erase_key("mac");
    else config_set_str_batch("mac", cap(f["mac"], sizeof(((deskbot_cfg_t *)0)->mac) - 1).c_str());
  }
  if (f.count("wake")) {
    int w = atoi(f["wake"].c_str());
    config_set_int_batch("wake", (w >= 0 && w <= 2) ? w : 0);
  }
  if (f.count("sh1106")) config_set_int_batch("sh1106", atoi(f["sh1106"].c_str()) ? 1 : 0);
  if (f.count("mirror")) config_set_int_batch("mirror", atoi(f["mirror"].c_str()) ? 1 : 0);
  const char *pinKeys[] = {"sda", "scl", "sck", "ws", "sd"};
  for (const char *k : pinKeys) {
    if (f[k].empty()) continue;
    int pv = 0;
    if (config_parse_pin(f[k].c_str(), &pv) && config_pin_valid(pv))
      config_set_int_batch(k, pv);   /* else keep the old pin */
  }
  if (f.count("lowpins") && !f["lowpins"].empty()) config_set_str_batch("lowpins", cap(f["lowpins"], CFG_PINS_MAX - 1).c_str());
  if (f.count("highpins") && !f["highpins"].empty()) config_set_str_batch("highpins", cap(f["highpins"], CFG_PINS_MAX - 1).c_str());
  if (!f["campins"].empty()) config_set_str_batch("campins", cap(f["campins"], CFG_PINS_MAX - 1).c_str());
  bool webAuthOk = true;
  if (webAuthChanged) {
    webAuthOk = config_set_str_batch("webuser", newWebUser.c_str()) && webAuthOk;
    webAuthOk = config_set_str_batch("webpin", newWebPin.c_str()) && webAuthOk;
  }
  const bool commitOk = config_commit_batch();
  if (!webAuthOk || !commitOk) {
    ESP_LOGE(TAG, "NVS commit failed: settings not persisted");
    httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "salvarea in NVS a esuat");
    return ESP_FAIL;
  }
  deskbot_cfg_t saved;
  config_load(&saved);

  const std::string head = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
                           "<body style='background:#0e1114;color:#eceff3;font:18px system-ui;padding:30px'>";
  char why[128] = {0};
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Connection", "close");
  if (!config_has_wifi(&saved)) {
    std::string m = head + "Lipseste numele WiFi. <a style=color:#4cc2a1 href=/>Inapoi</a>";
    httpd_resp_send(r, m.c_str(), m.size());
    return ESP_OK;
  }
  if (net_connect(saved.ssid, saved.pass, 15000, why, sizeof(why))) {
    char ipbuf[24];
    net_ip(ipbuf, sizeof(ipbuf));
    std::string m = head + "Conectat! IP: " + ipbuf + "<br>Repornesc...";
    httpd_resp_send(r, m.c_str(), m.size());
    vTaskDelay(pdMS_TO_TICKS(1200));
    esp_restart();
  } else {
    std::string msg = why;
    if (s_msgMux) xSemaphoreTake(s_msgMux, portMAX_DELAY);
    gWhy = msg;
    if (s_msgMux) xSemaphoreGive(s_msgMux);
    std::string m = head + "<b>WiFi esuat:</b> " + htmlEsc(msg) + "<br><br>Setarile au fost salvate. <a style=color:#4cc2a1 href=/>Inapoi</a>";
    httpd_resp_send(r, m.c_str(), m.size());
  }
  return ESP_OK;
}

static esp_err_t on404(httpd_req_t *r, httpd_err_code_t) {
  httpd_resp_set_status(r, "302 Found");
  httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
  httpd_resp_send(r, "", 0);
  return ESP_OK;
}

[[noreturn]] void portal_run(const std::string &why) {
  if (!s_msgMux) s_msgMux = xSemaphoreCreateMutex();
  if (s_msgMux) xSemaphoreTake(s_msgMux, portMAX_DELAY);
  gWhy = why;
  if (s_msgMux) xSemaphoreGive(s_msgMux);
  webserver_stop();
  net_init();
  esp_wifi_disconnect();
  static bool apCreated = false;
  if (!apCreated) {
    esp_netif_t *apn = esp_netif_create_default_wifi_ap();
    if (apn) apCreated = true;
    else ESP_LOGE(TAG, "esp_netif_create_default_wifi_ap a esuat");
  }
  esp_err_t pe = esp_wifi_set_mode(WIFI_MODE_APSTA);
  if (pe != ESP_OK) ESP_LOGE(TAG, "esp_wifi_set_mode(APSTA): %s", esp_err_to_name(pe));
  /* If net_init() failed before esp_wifi_start(), the AP would never come up:
     the setup portal is the last recovery path, so make sure the radio runs.
     ESP_ERR_WIFI_STATE (already started) is harmless. */
  esp_wifi_start();
  esp_wifi_set_max_tx_power(52);

  wifi_config_t ap = {};
  snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", "Deskbot-Setup");
  ap.ap.ssid_len = (uint8_t)strlen((const char *)ap.ap.ssid);
  ap.ap.channel = 1;
  ap.ap.max_connection = 4;
  ap.ap.authmode = WIFI_AUTH_OPEN;
  /* No ESP_ERROR_CHECK: if the AP cannot be configured we still keep the web
     portal task alive (a reboot loop would leave the user with no way in). */
  pe = esp_wifi_set_config(WIFI_IF_AP, &ap);
  if (pe != ESP_OK) ESP_LOGE(TAG, "esp_wifi_set_config(AP): %s", esp_err_to_name(pe));

  wifi_scan_config_t sc = {};
  if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
    uint16_t n = 15;
    wifi_ap_record_t recs[15];
    if (esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
      gNets.clear();
      for (int i = 0; i < n; i++) {
        gNets += "<option value=\"" + htmlEsc((const char *)recs[i].ssid) + "\">";
      }
    }
  }

  xTaskCreate(dnsTask, "dns", 4096, nullptr, 3, nullptr);
  httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
  hc.max_uri_handlers = 8;
  hc.stack_size = 10240;
  hc.lru_purge_enable = true;
  hc.max_open_sockets = 4;
  httpd_handle_t srv = nullptr;
  if (httpd_start(&srv, &hc) != ESP_OK) {
    ESP_LOGE(TAG, "httpd_start esuat in portal");
  } else {
    httpd_uri_t uRoot = {};
    uRoot.uri = "/";
    uRoot.method = HTTP_GET;
    uRoot.handler = onRoot;

    httpd_uri_t uSave = {};
    uSave.uri = "/save";
    uSave.method = HTTP_POST;
    uSave.handler = onSave;

    httpd_register_uri_handler(srv, &uRoot);
    httpd_register_uri_handler(srv, &uSave);
    httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, on404);
  }

  ESP_LOGI(TAG, "Portal activ: WiFi 'Deskbot-Setup' -> http://192.168.4.1");
  vTaskDelay(pdMS_TO_TICKS(300000));
  esp_restart();
}
