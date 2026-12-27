// SPDX-License-Identifier: GPL-3.0-or-later
#include "webserver.h"
#include "panel_html.h"
#include "webparams.h"


#include "mem.h"
#include "rtos_guard.h"
#include "config.h"
#include "ai.h"
#include "net.h"
#include "cam.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <string>
#include <map>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "esp_timer.h"
#include <atomic>

using webparams::urlDec;
using webparams::parseForm;
using webparams::jsonValuePos;
using webparams::jsonGetStr;
using webparams::bodyIsJson;
using webparams::getParam;
using webparams::getBoolParam;
using webparams::getIntParam;
using webparams::getFloatParam;
using webparams::getInt64Param;

/* Reads the request body into `body`. When `ok` is given it is set to false if
   the body was truncated or the socket failed, so a state-changing handler can
   answer 400 instead of pretending the write succeeded. A request with no body
   (content_len == 0) is not an error. HTTPD_SOCK_ERR_TIMEOUT is transient, so a
   slow client gets a few retries before we give up. */
static std::string readBody(httpd_req_t *r, size_t maxLen, bool *ok = nullptr) {
  if (ok) *ok = true;
  if (r->content_len == 0) return "";
  if ((size_t)r->content_len > maxLen) { if (ok) *ok = false; return ""; }
  std::string body((size_t)r->content_len, '\0');
  size_t got = 0;
  int timeouts = 0;
  while (got < (size_t)r->content_len) {
    int n = httpd_req_recv(r, &body[got], r->content_len - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) {
      if (++timeouts <= 10) { vTaskDelay(1); continue; }
      if (ok) *ok = false;
      return "";
    }
    if (n <= 0) { if (ok) *ok = false; return ""; }
    timeouts = 0;
    got += (size_t)n;
  }
  body.resize(got);
  return body;
}

#include <cmath>
#include <cstring>
#include <strings.h>
#include <cstdint>
#include "esp_heap_caps.h"
#include "thermal.h"
#include "behavior.h"
#include "ota.h"
#include "ota_auth.h"
#include "remote.h"
#include "webguard.h"
#include "b64.h"
#include "nvs.h"

static const char *TAG = "web";
static httpd_handle_t gSrv = nullptr;
static deskbot_web_hooks_t gHooks = {};
static std::atomic<bool> s_rebootPending{false};
static uint32_t s_rebootDelayMs = 0;
static std::atomic<int> s_camJobState{0};
static SemaphoreHandle_t s_camJobMux = nullptr;
static uint8_t *s_camJobJpg = nullptr;
static size_t s_camJobLen = 0;

static void rebootTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(s_rebootDelayMs));
  esp_restart();
  vTaskDelete(nullptr);
}

static bool scheduleReboot(uint32_t delayMs) {
  bool expected = false;
  if (!s_rebootPending.compare_exchange_strong(expected, true)) return false;
  s_rebootDelayMs = delayMs;
  if (xTaskCreate(rebootTask, "reboot", 3072, nullptr, 3, nullptr) != pdPASS) {
    s_rebootPending = false;
    return false;
  }
  return true;
}

static void camJobTask(void *) {
  uint8_t *jpg = nullptr;
  size_t len = 0;
  bool ok = cam_photo(&jpg, &len) && jpg && len > 0;
  if (s_camJobMux && xSemaphoreTake(s_camJobMux, portMAX_DELAY) == pdTRUE) {
    s_camJobJpg = ok ? jpg : nullptr;
    s_camJobLen = ok ? len : 0;
    xSemaphoreGive(s_camJobMux);
  } else {
    ok = false;
  }
  if (!ok && jpg) mem::release(jpg);
  s_camJobState.store(ok ? 2 : 3);
  vTaskDelete(nullptr);
}

static bool startCamJob() {
  int expected = 0;
  if (!s_camJobState.compare_exchange_strong(expected, 1)) return false;
  if (!s_camJobMux || xTaskCreate(camJobTask, "camjob", 8192, nullptr, 1, nullptr) != pdPASS) {
    s_camJobState.store(0);
    return false;
  }
  return true;
}

static esp_err_t sendCamPending(httpd_req_t *r) {
  httpd_resp_set_status(r, "202 Accepted");
  httpd_resp_set_hdr(r, "Retry-After", "1");
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_sendstr(r, "{\"pending\":true}");
}

static std::string htmlEsc(const std::string &s) {
  std::string o;
  o.reserve(s.size());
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

static std::string jsonEsc(const char *src) {
  std::string o;
  if (!src) return o;
  for (const char *p = src; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c >= 0x20) o.push_back((char)c);
  }
  return o;
}

static void addCors(httpd_req_t *r) {
  /* No wildcard: the panel is served from this device, so it never needs CORS,
     and `Access-Control-Allow-Origin: *` would let any visited website read
     /api/status (SSID, IP) or post commands with a plain fetch(). */
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
}

static esp_err_t onOptions(httpd_req_t *r) {
  addCors(r);
  httpd_resp_set_status(r, "204 No Content");
  httpd_resp_send(r, nullptr, 0);
  return ESP_OK;
}

static esp_err_t sendChunkedFlash(httpd_req_t *r, const char *data, size_t len) {
  const size_t CHUNK = 4096;
  size_t off = 0;
  while (off < len) {
    size_t n = len - off;
    if (n > CHUNK) n = CHUNK;
    esp_err_t e = httpd_resp_send_chunk(r, data + off, (ssize_t)n);
    if (e != ESP_OK) return e;
    off += n;
  }
  return httpd_resp_send_chunk(r, nullptr, 0);
}


static esp_err_t onRoot(httpd_req_t *r) {
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return sendChunkedFlash(r, INDEX_HTML, sizeof(INDEX_HTML) - 1);
}

static esp_err_t onLicense(httpd_req_t *r) {
  const char *txt =
    "Deskbot ESP-IDF Firmware & Web Server\n"
    "Copyright (c) 2026 Ernest Bodisteanu\n"
    "\n"
    "Acest program este software liber: il puteti redistribui si/sau modifica\n"
    "in termenii licentei GNU General Public License publicata de Free Software\n"
    "Foundation, versiunea 3 sau (la alegerea dvs.) orice versiune ulterioara.\n"
    "\n"
    "Textul complet se afla in fisierul LICENSE din pachetul sursa:\n"
    "https://www.gnu.org/licenses/gpl-3.0.txt\n";
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  httpd_resp_send(r, txt, strlen(txt));
  return ESP_OK;
}

static esp_err_t onConfig(httpd_req_t *r) {
  deskbot_cfg_t c;
  config_load(&c);
  char webuser[CFG_STR_MAX] = {0};
  char webpin[CFG_STR_MAX] = {0};
  config_get_str("webuser", webuser, sizeof(webuser), "");
  config_get_str("webpin", webpin, sizeof(webpin), "");
  char ipbuf[24] = {0};
  net_ip(ipbuf, sizeof(ipbuf));
  std::string h =
    "<!doctype html><html lang=ro><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1,viewport-fit=cover'><meta name=theme-color content='#0e1114'><title>Deskbot Configurare</title>"
    "<style>*{box-sizing:border-box}body{background:#0e1114;color:#eceff3;font:14px/1.45 system-ui,-apple-system,sans-serif;margin:0}"
    "header{position:sticky;top:0;background:rgba(14,17,20,.95);border-bottom:1px solid #262c33;padding:0 16px;height:60px;display:flex;align-items:center;justify-content:space-between}"
    "header a{color:#4cc2a1;text-decoration:none;font-size:13px;font-weight:500}"
    "main{max-width:560px;margin:0 auto;padding:22px 16px 36px}"
    ".card{background:#15191e;border:1px solid #262c33;border-radius:16px;padding:20px}"
    "input,select,button{width:100%;font:inherit;font-size:15px;min-height:44px;padding:10px 12px;margin:4px 0 12px;border-radius:10px;border:1px solid #262c33;background:#0e1114;color:#eceff3;touch-action:manipulation}"
    "input:focus,select:focus{outline:none;border-color:#4cc2a1}"
    "button{background:#4cc2a1;color:#06201a;font-weight:600;border:0;cursor:pointer;margin-top:6px}label{font-size:12px;color:#94a0ad}h2{margin:0 0 6px;font-size:18px}</style>"
    "<header><b style='font-size:16px'>Deskbot ESP32-S3</b><a href=/>&larr; Înapoi la Panou</a></header><main><div class=card>"
    "<h2>Configurare WiFi &amp; Chei API</h2>"
    "<p style='color:#94a0ad;font-size:12px;margin:0 0 16px'>Activ pe: <code>http://" + htmlEsc(ipbuf) + "</code> și <code>http://" DESKBOT_HOSTNAME ".local</code></p>"
    "<form method=post action=/save>"
    "<label>WiFi (2.4 GHz)</label><input name=ssid value=\"" + htmlEsc(c.ssid) + "\">"
    "<label>Parola WiFi (" + std::string(c.pass[0] ? "salvată; gol = păstrează" : "NESALVATĂ") + ")</label><input name=pass type=password>"
    "<label>Cheie Groq (" + std::string(c.groq_key[0] ? "salvată; - șterge" : "lipsă") + ")</label><input name=groq type=password placeholder='gsk_...'>"
    "<label>Cheie Gemini rezervă (" + std::string(c.gemini_key[0] ? "salvată; - șterge" : "lipsă") + ")</label><input name=gemini type=password placeholder='AIza...'>"
    "<label>Activare microfon</label><select name=wake>"
    "<option value=0" + std::string(c.wake == 0 ? " selected" : "") + ">Wake word \"Hi ESP\"</option>"
    "<option value=1" + std::string(c.wake == 1 ? " selected" : "") + ">Buton BOOT</option>"
    "<option value=2" + std::string(c.wake == 2 ? " selected" : "") + ">Mereu ascult</option></select>"
    "<label>Cameră OV5640 (răcire)</label><select name=cammode>"
    "<option value=0" + std::string(c.cam_mode == 0 ? " selected" : "") + ">Eco (Rece · standby 0x3008)</option>"
    "<option value=1" + std::string(c.cam_mode == 1 ? " selected" : "") + ">Doar la poză (0°C standby permanent)</option>"
    "<option value=2" + std::string(c.cam_mode == 2 ? " selected" : "") + ">Continuu 10 MHz</option></select>"
    "<label>Provider AI</label><select name=aiprov>"
    "<option value=auto" + std::string(strcmp(c.ai_provider, "groq") != 0 && strcmp(c.ai_provider, "gemini") != 0 ? " selected" : "") + ">Auto (Groq &rarr; Gemini)</option>"
    "<option value=groq" + std::string(strcmp(c.ai_provider, "groq") == 0 ? " selected" : "") + ">Doar Groq</option>"
    "<option value=gemini" + std::string(strcmp(c.ai_provider, "gemini") == 0 ? " selected" : "") + ">Doar Gemini</option></select>"
    "<label>Model Chat (gol = auto; schimbare fără restart și în Panou)</label><input name=aimodel value=\"" + htmlEsc(c.ai_model) + "\" placeholder='ex: openai/gpt-oss-120b'>"
    "<label>Utilizator panou</label><input name=webuser value=\"" + htmlEsc(webuser) + "\" maxlength=63 autocomplete=username>"
    "<label>Parola panou (gol = neschimbata)</label><input type=password name=webpin maxlength=127 autocomplete=new-password>"
    "<p style='color:#94a0ad;font-size:12px;margin:-6px 0 12px'>La prima configurare utilizatorul si parola sunt obligatorii. Gol = pastreaza; pentru schimbare completeaza ambele campuri. OTA cere aceleasi credențiale.</p>"
    "<label>MAC PC pentru Wake-on-LAN</label><input name=mac value=\"" + htmlEsc(c.mac) + "\" placeholder='aa:bb:cc:dd:ee:ff'>"
    "<label>Oraș vreme (Open-Meteo; gol = Chisinau)</label><input name=wxcity value=\"" + htmlEsc(c.wx_city) + "\" placeholder='Chisinau'>"
    "<details><summary style='margin:6px 0 10px;cursor:pointer;color:#4cc2a1;font-size:13px'>Hardware / Pini (avansat — editați și în tabul Pini)</summary>"
    "<label>Tip OLED</label><select name=sh1106><option value=0" + std::string(c.sh1106 ? "" : " selected") + ">SSD1306</option><option value=1" + std::string(c.sh1106 ? " selected" : "") + ">SH1106</option></select>"
    "<label>Camera răsturnată</label><select name=mirror><option value=0" + std::string(c.mirror ? "" : " selected") + ">Nu</option><option value=1" + std::string(c.mirror ? " selected" : "") + ">Da</option></select>"
    "<label>OLED SDA</label><input name=sda value=" + std::to_string(c.sda) + ">"
    "<label>OLED SCL</label><input name=scl value=" + std::to_string(c.scl) + ">"
    "<label>Mic SCK</label><input name=sck value=" + std::to_string(c.sck) + ">"
    "<label>Mic WS</label><input name=ws value=" + std::to_string(c.ws) + ">"
    "<label>Mic SD</label><input name=sd value=" + std::to_string(c.sd) + ">"
    "<label>Pini LOW</label><input name=lowpins value=\"" + htmlEsc(c.low_pins) + "\">"
    "<label>Pini HIGH</label><input name=highpins value=\"" + htmlEsc(c.high_pins) + "\">"
    "<label>Camera (14 pini)</label><input name=campins value=\"" + htmlEsc(c.cam_pins) + "\">"
    "</details><button>Salvează setările &amp; Repornește</button></form>"
    "<p style='font-size:12px;color:#7c8794;margin:8px 0 0'>Licență <a style='color:#4cc2a1' href=/license>GNU GPL v3.0</a></p></div></main>";
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_send(r, h.c_str(), h.size());
  return ESP_OK;
}

static esp_err_t onConfigJson(httpd_req_t *r) {
  addCors(r);
  deskbot_cfg_t c;
  config_load(&c);
  std::string j = "{";
  j += "\"ssid\":\"" + jsonEsc(c.ssid) + "\",";
  j += "\"has_pass\":" + std::string(c.pass[0] ? "true" : "false") + ",";
  j += "\"has_groq\":" + std::string(c.groq_key[0] ? "true" : "false") + ",";
  j += "\"has_gemini\":" + std::string(c.gemini_key[0] ? "true" : "false") + ",";
  j += "\"ai_provider\":\"" + jsonEsc(c.ai_provider[0] ? c.ai_provider : "auto") + "\",";
  j += "\"ai_model\":\"" + jsonEsc(c.ai_model) + "\",";
  j += "\"vis_model\":\"" + jsonEsc(c.vis_model) + "\",";
  j += "\"cam_mode\":" + std::to_string(c.cam_mode) + ",";
  j += "\"mac\":\"" + jsonEsc(c.mac) + "\",";
  j += "\"wx_city\":\"" + jsonEsc(c.wx_city) + "\",";
  j += "\"wake\":" + std::to_string(c.wake) + ",";
  j += "\"sh1106\":" + std::to_string(c.sh1106) + ",";
  j += "\"mirror\":" + std::to_string(c.mirror) + ",";
  j += "\"sda\":" + std::to_string(c.sda) + ",";
  j += "\"scl\":" + std::to_string(c.scl) + ",";
  j += "\"sck\":" + std::to_string(c.sck) + ",";
  j += "\"ws\":" + std::to_string(c.ws) + ",";
  j += "\"sd\":" + std::to_string(c.sd) + ",";
  j += "\"low_pins\":\"" + jsonEsc(c.low_pins) + "\",";
  j += "\"high_pins\":\"" + jsonEsc(c.high_pins) + "\",";
  j += "\"cam_pins\":\"" + jsonEsc(c.cam_pins) + "\"";
  j += "}";
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_send(r, j.c_str(), j.size());
  return ESP_OK;
}

static void loadWebAuth();

static esp_err_t onSave(httpd_req_t *r) {
  bool bodyOk = false;
  std::string body = readBody(r, 8192, &bodyOk);
  if (!bodyOk || body.empty()) {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid body");
    return ESP_FAIL;
  }
  auto f = parseForm(body);
  deskbot_cfg_t oldc;
  config_load(&oldc);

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

  bool wifiChanged = (!f["ssid"].empty() && f["ssid"] != oldc.ssid) || !f["pass"].empty();
  /* Batch NVS: o singură transacție pentru toate setările.
     Every value is capped to the size of the field it lands in: a longer
     pasted value used to be stored (bloating NVS) and then silently dropped
     to the default on the next boot. */
  auto cap = [](const std::string &s, size_t n) { return s.size() > n ? s.substr(0, n) : s; };
  const int WMAX = 2, CMAX = 2;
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
  /* wc.sta.ssid/password are 32/64 bytes in esp_wifi: storing a longer SSID or
     password only made the panel show a value the radio could never use. */
  if (!f["ssid"].empty()) config_set_str_batch("ssid", cap(f["ssid"], 31).c_str());
  if (!f["pass"].empty()) config_set_str_batch("pass", cap(f["pass"], 63).c_str());
  saveKeyBatch("groqkey", cap(f["groq"], CFG_STR_MAX - 1));
  saveKeyBatch("geminikey", cap(f["gemini"], CFG_STR_MAX - 1));
  bool webAuthOk = true;
  if (webAuthChanged) {
    webAuthOk = config_set_str_batch("webuser", newWebUser.c_str()) && webAuthOk;
    webAuthOk = config_set_str_batch("webpin", newWebPin.c_str()) && webAuthOk;
  }
  /* "-" (or empty) clears the MAC, exactly like the config portal; storing the
     literal "-" left WoL sending to an invalid address. */
  if (f.count("mac")) {
    if (f["mac"].empty() || f["mac"] == "-") config_erase_key("mac");
    else config_set_str_batch("mac", cap(f["mac"], sizeof(oldc.mac) - 1).c_str());
  }
  if (f.count("wake")) {
    int w = atoi(f["wake"].c_str());
    if (w < 0 || w > WMAX) w = 0;
    config_set_int_batch("wake", w);
  }
  if (f.count("cammode")) {
    int m = atoi(f["cammode"].c_str());
    if (m < 0 || m > CMAX) m = 0;
    config_set_int_batch("cammode", m);
  }
  if (f.count("aiprov")) {
    std::string ap = cap(f["aiprov"], sizeof(oldc.ai_provider) - 1);
    if (ap != "groq" && ap != "gemini") ap = "auto";
    config_set_str_batch("aiprov", ap.c_str());
  }
  if (f.count("aimodel")) config_set_str_batch("aimodel", cap(f["aimodel"], sizeof(oldc.ai_model) - 1).c_str());
  if (f.count("wxcity")) {
    std::string city = f["wxcity"];
    while (!city.empty() && (unsigned char)city.front() <= ' ') city.erase(0, 1);
    while (!city.empty() && (unsigned char)city.back() <= ' ') city.pop_back();
    if (city.empty() || city == "-") city = "Chisinau";
    config_set_str_batch("wxcity", cap(city, sizeof(oldc.wx_city) - 1).c_str());
  }
  if (f.count("sh1106")) config_set_int_batch("sh1106", atoi(f["sh1106"].c_str()) ? 1 : 0);
  if (f.count("mirror")) {
    int nm = atoi(f["mirror"].c_str()) ? 1 : 0;
    config_set_int_batch("mirror", nm);
    if (nm != oldc.mirror) {
      config_erase_key("cam_vf");
      config_erase_key("cam_hm");
    }
  }
  const char *pinKeys[] = {"sda", "scl", "sck", "ws", "sd"};
  for (const char *k : pinKeys) {
    if (f[k].empty()) continue;
    int pv = 0;
    if (config_parse_pin(f[k].c_str(), &pv) && config_pin_valid(pv))
      config_set_int_batch(k, pv);   /* else keep the old pin */
  }
  if (f.count("lowpins"))  config_set_str_batch("lowpins", cap(f["lowpins"], CFG_PINS_MAX - 1).c_str());
  if (f.count("highpins")) config_set_str_batch("highpins", cap(f["highpins"], CFG_PINS_MAX - 1).c_str());
  if (!f["campins"].empty()) config_set_str_batch("campins", cap(f["campins"], CFG_PINS_MAX - 1).c_str());
  const bool commitOk = config_commit_batch();
  if (!webAuthOk || !commitOk) {
    ESP_LOGE("web", "NVS commit failed: settings not persisted");
    httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "salvarea in NVS a esuat");
    return ESP_FAIL;
  }
  loadWebAuth();

  const std::string head =
    "<!doctype html><html lang=ro><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<body style='background:#0e1114;color:#eceff3;font:16px system-ui;padding:30px;max-width:480px;margin:auto'>";
  std::string m = head + "<b>Setări salvate în NVS.</b><br><br>Repornesc robotul ca să aplic toate schimbările... "
    + (wifiChanged ? "Reconectare la noua rețea WiFi." : "Va reveni la http://" DESKBOT_HOSTNAME ".local")
    + "<br><br><a style=color:#4cc2a1 href=/>Înapoi la panou</a>";
  if (!scheduleReboot(2000)) {
    ESP_LOGE(TAG, "reboot task unavailable");
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_sendstr(r, "reboot task unavailable");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Connection", "close");
  httpd_resp_send(r, m.c_str(), m.size());
  return ESP_OK;
}

static esp_err_t onStatus(httpd_req_t *r) {
  addCors(r);
  deskbot_web_status_t st = {};
  if (gHooks.get_status) gHooks.get_status(&st);
  bool vf = false, hm = false;
  cam_get_flip(&vf, &hm);
  std::string j = "{";
  j += "\"ip\":\"" + jsonEsc(st.ip) + "\",";
  j += "\"mdns\":\"" + jsonEsc(st.mdns) + "\",";
  j += "\"url\":\"http://" + jsonEsc(st.ip) + "\",";
  j += "\"mdns_url\":\"http://" + jsonEsc(st.mdns) + "\",";
  j += "\"ssid\":\"" + jsonEsc(st.ssid) + "\",";
  j += "\"rssi\":" + std::to_string(st.rssi) + ",";
  j += "\"wake_mode\":" + std::to_string(st.wake_mode) + ",";
  j += "\"mood\":\"" + jsonEsc(st.mood) + "\",";
  j += "\"subtitle\":\"" + jsonEsc(st.subtitle) + "\",";
  j += "\"sub_on\":" + std::string(st.sub_on ? "true" : "false") + ",";
  j += "\"cam_ok\":" + std::string(st.cam_ok ? "true" : "false") + ",";
  j += "\"cam_vflip\":" + std::string(vf ? "true" : "false") + ",";
  j += "\"cam_hmirror\":" + std::string(hm ? "true" : "false") + ",";
  j += "\"mic_ok\":" + std::string(st.mic_ok ? "true" : "false") + ",";
  j += "\"listening\":" + std::string(st.listening ? "true" : "false") + ",";
  j += "\"busy\":" + std::string(st.busy ? "true" : "false") + ",";
  j += "\"away\":" + std::string(st.away ? "true" : "false") + ",";
  j += "\"moving\":" + std::string(st.moving ? "true" : "false") + ",";
  j += "\"pres_ok\":" + std::string(st.pres_ok ? "true" : "false") + ",";
  j += "\"pres_diff\":" + std::to_string(st.pres_diff) + ",";
  j += "\"pres_frames\":" + std::to_string(st.pres_frames) + ",";
  {
    /* NaN/inf would produce invalid JSON ("pres_x":nan) and break the panel. */
    float px = std::isfinite(st.pres_x) ? st.pres_x : 0.0f;
    float py = std::isfinite(st.pres_y) ? st.pres_y : 0.0f;
    char pbuf[64];
    snprintf(pbuf, sizeof(pbuf), "\"pres_x\":%.2f,\"pres_y\":%.2f,", (double)px, (double)py);
    j += pbuf;
  }
  j += "\"sh1106\":" + std::string(st.sh1106 ? "true" : "false") + ",";
  j += "\"mirror\":" + std::string(st.mirror ? "true" : "false") + ",";
  j += "\"ask_worker_ok\":" + std::string(st.ask_worker_ok ? "true" : "false") + ",";
  j += "\"has_groq\":" + std::string(st.has_groq ? "true" : "false") + ",";
  j += "\"has_gemini\":" + std::string(st.has_gemini ? "true" : "false") + ",";
  j += "\"has_mac\":" + std::string(st.has_mac ? "true" : "false") + ",";
  j += "\"ai_provider\":\"" + jsonEsc(st.ai_provider[0] ? st.ai_provider : "auto") + "\",";
  j += "\"ai_model\":\"" + jsonEsc(st.ai_model) + "\",";
  j += "\"vis_model\":\"" + jsonEsc(st.vis_model) + "\",";
  j += "\"cam_mode\":" + std::to_string(st.cam_mode) + ",";
  j += "\"cam_sleeping\":" + std::string(st.cam_sleeping ? "true" : "false") + ",";
  j += "\"free_heap\":" + std::to_string(st.free_heap) + ",";
  j += "\"total_heap\":" + std::to_string(st.total_heap) + ",";
  j += "\"min_heap\":" + std::to_string(st.min_heap) + ",";
  j += "\"largest_heap\":" + std::to_string(st.largest_heap) + ",";
  j += "\"free_psram\":" + std::to_string(st.free_psram) + ",";
  j += "\"total_psram\":" + std::to_string(st.total_psram) + ",";
  j += "\"min_psram\":" + std::to_string(st.min_psram) + ",";
  j += "\"largest_psram\":" + std::to_string(st.largest_psram) + ",";
  j += "\"reset_reason\":" + std::to_string(st.reset_reason) + ",";
  j += "\"last_stage\":\"" + jsonEsc(st.last_stage) + "\",";
  j += "\"uptime_s\":" + std::to_string(st.uptime_s) + ",";
  j += "\"mic_level\":" + std::to_string(st.mic_level) + ",";
  j += "\"fps\":" + std::to_string(st.fps) + ",";
  j += "\"frames_skipped\":" + std::to_string(st.frames_skipped) + ",";
  j += "\"brightness\":" + std::to_string(st.brightness) + ",";
  j += "\"timer_left_s\":" + std::to_string(st.timer_left_s) + ",";
  j += "\"stack_ui\":" + std::to_string(st.stack_ui) + ",";
  j += "\"stack_mic\":" + std::to_string(st.stack_mic) + ",";
  j += "\"stack_ask\":" + std::to_string(st.stack_ask) + ",";
  j += "\"stack_cam\":" + std::to_string(st.stack_cam) + ",";
  j += "\"stack_thermal\":" + std::to_string(st.stack_thermal) + ",";
  {
    char cam_state_s[16] = "ok";
    strncpy(cam_state_s, thermal_state_name(thermal_state()), sizeof(cam_state_s) - 1);
    cam_state_s[sizeof(cam_state_s) - 1] = '\0';
    float soc_c = thermal_soc_celsius();
    uint32_t cam_active_ms = thermal_cam_active_ms_recent();
    const char *beh_s = behavior_state_name(behavior_state());
    bool ota_pend = ota_pending_verify();
    char tbuf[192];
    if (std::isfinite(soc_c)) {
      snprintf(tbuf, sizeof(tbuf),
               "\"cam_state\":\"%s\",\"soc_temp_c\":%.2f,\"cam_active_ms_60s\":%lu,\"behavior\":\"%s\",\"ota_pending\":%s,",
               cam_state_s, (double)soc_c, (unsigned long)cam_active_ms, beh_s, ota_pend ? "true" : "false");
    } else {
      snprintf(tbuf, sizeof(tbuf),
               "\"cam_state\":\"%s\",\"soc_temp_c\":null,\"cam_active_ms_60s\":%lu,\"behavior\":\"%s\",\"ota_pending\":%s,",
               cam_state_s, (unsigned long)cam_active_ms, beh_s, ota_pend ? "true" : "false");
    }
    j += tbuf;
  }
  j += "\"license\":\"" DESKBOT_LICENSE "\"";
  j += "}";
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_send(r, j.c_str(), j.size());
  return ESP_OK;
}

/* A state-changing handler whose body could not be read must not answer
   {"ok":true}: the client would think the command ran. */
static esp_err_t bodyError(httpd_req_t *r) {
  httpd_resp_set_status(r, "400 Bad Request");
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"corp incomplet\"}");
  return ESP_OK;
}

static esp_err_t onMood(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 512, &ok);
  if (!ok) return bodyError(r);
  std::string m = getParam(body, "mood");
  if (!m.empty() && gHooks.set_mood) gHooks.set_mood(m.c_str());
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onSay(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 1024, &ok);
  if (!ok) return bodyError(r);
  std::string text = getParam(body, "text");
  std::string mood = getParam(body, "mood");
  if (gHooks.set_subtitle) gHooks.set_subtitle(text.c_str(), mood.empty() ? "happy" : mood.c_str());
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onWake(httpd_req_t *r) {
  addCors(r);
  if (gHooks.trigger_wake) gHooks.trigger_wake();
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onAnim(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 64, &ok);
  if (!ok) return bodyError(r);
  const char *p = strstr(body.c_str(), "\"id\":");
  int id = p ? atoi(p + 5) : -1;
  if (id < 0 || id > 21 || !gHooks.play_anim) {
    httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "bad id");
    return ESP_FAIL;
  }
  gHooks.play_anim(id);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onShowIp(httpd_req_t *r) {
  addCors(r);
  if (gHooks.trigger_show_ip) gHooks.trigger_show_ip();
  char ipbuf[24] = {0};
  net_ip(ipbuf, sizeof(ipbuf));
  std::string txt = std::string("http://") + ipbuf + " | " DESKBOT_HOSTNAME ".local";
  ESP_LOGI(TAG, "API /api/show-ip -> %s", txt.c_str());
  std::string out = std::string("{\"ok\":true,\"ip\":\"") + jsonEsc(ipbuf) +
                    "\",\"mdns\":\"" DESKBOT_HOSTNAME ".local\",\"text\":\"" +
                    jsonEsc(txt.c_str()) + "\"}";
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_send(r, out.c_str(), out.size());
  return ESP_OK;
}

static esp_err_t onTimePost(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 256, &ok);
  if (!ok) return bodyError(r);
  int64_t epoch = getInt64Param(body, "epoch", 0);
  if (!net_set_epoch(epoch)) {
    httpd_resp_set_status(r, "400 Bad Request");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"invalid epoch\"}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onChat(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 1024, &ok);
  if (!ok) return bodyError(r);
  std::string msg = getParam(body, "message");
  if (msg.empty()) {
    httpd_resp_set_status(r, "400 Bad Request");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"empty message\"}");
    return ESP_OK;
  }
  ESP_LOGI(TAG, "API /api/chat: %s", msg.c_str());
  if (gHooks.exec_local) {
    char localTxt[160] = {0};
    char localMood[24] = {0};
    if (gHooks.exec_local(msg.c_str(), localTxt, sizeof(localTxt), localMood, sizeof(localMood))) {
      std::string out = std::string("{\"ok\":true,\"local\":true,\"text\":\"") +
                        jsonEsc(localTxt) + "\",\"mood\":\"" +
                        jsonEsc(localMood[0] ? localMood : "neutral") + "\"}";
      httpd_resp_set_type(r, "application/json; charset=utf-8");
      httpd_resp_send(r, out.c_str(), out.size());
      return ESP_OK;
    }
  }
  if (!gHooks.queue_chat || !gHooks.queue_chat(msg.c_str())) {
    httpd_resp_set_status(r, "409 Conflict");
    httpd_resp_set_type(r, "application/json; charset=utf-8");
    httpd_resp_sendstr(r, "{\"ok\":false,\"busy\":true,\"error\":\"robot ocupat\"}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true,\"queued\":true}");
  return ESP_OK;
}

static esp_err_t onCam(httpd_req_t *r) {
  addCors(r);
  if (!cam_ok()) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"error\":\"camera unavailable\"}");
    return ESP_OK;
  }
  {
    /* Thermal refusal is a deliberate "come back later", not a failure: tell the
       panel how long to wait instead of letting it retry (and toast) every
       second. The limits themselves are untouched. */
    const char *why = nullptr;
    if (s_camJobState.load() == 0 && !thermal_cam_allowed(&why)) {
      int waitS = thermal_cam_retry_after_s(why);
      if (waitS <= 0) waitS = 6;
      char hdr[12];
      snprintf(hdr, sizeof(hdr), "%d", waitS);
      char body[128];
      snprintf(body, sizeof(body),
               "{\"error\":\"camera cooling\",\"reason\":\"%s\",\"retry_after\":%d}",
               why ? why : "thermal", waitS);
      httpd_resp_set_status(r, "429 Too Many Requests");
      httpd_resp_set_hdr(r, "Retry-After", hdr);
      httpd_resp_set_type(r, "application/json");
      httpd_resp_sendstr(r, body);
      return ESP_OK;
    }
  }
  int state = s_camJobState.load();
  if (state == 0 && !startCamJob()) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"error\":\"capture worker unavailable\"}");
    return ESP_OK;
  }
  state = s_camJobState.load();
  if (state == 0 || state == 1) return sendCamPending(r);
  if (state == 3) {
    s_camJobState.store(0);
    httpd_resp_set_status(r, "500 Internal Server Error");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"error\":\"capture failed\"}");
    return ESP_OK;
  }
  if (state != 2 || !s_camJobMux || xSemaphoreTake(s_camJobMux, portMAX_DELAY) != pdTRUE) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"error\":\"capture result unavailable\"}");
    return ESP_OK;
  }
  uint8_t *jpg = s_camJobJpg;
  size_t len = s_camJobLen;
  s_camJobJpg = nullptr;
  s_camJobLen = 0;
  s_camJobState.store(0);
  xSemaphoreGive(s_camJobMux);
  if (!jpg || len == 0) {
    httpd_resp_set_status(r, "500 Internal Server Error");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"error\":\"capture failed\"}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "image/jpeg");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  esp_err_t res = httpd_resp_send(r, (const char *)jpg, len);
  mem::release(jpg);
  return res;
}

static esp_err_t onCamFlipGet(httpd_req_t *r) {
  addCors(r);
  bool vf = false, hm = false;
  cam_get_flip(&vf, &hm);
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"vflip\":%s,\"hmirror\":%s}", vf ? "true" : "false", hm ? "true" : "false");
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_sendstr(r, buf);
  return ESP_OK;
}

static esp_err_t onCamFlipPost(httpd_req_t *r) {
  addCors(r);
  bool vf = false, hm = false;
  cam_get_flip(&vf, &hm);
  bool ok = false;
  std::string body = readBody(r, 256, &ok);
  if (!ok) return bodyError(r);
  vf = getBoolParam(body, "vflip", vf);
  hm = getBoolParam(body, "hmirror", hm);
  cam_set_flip(vf, hm);
  config_set_int("cam_vf", vf ? 1 : 0);
  config_set_int("cam_hm", hm ? 1 : 0);
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"vflip\":%s,\"hmirror\":%s}", vf ? "true" : "false", hm ? "true" : "false");
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, buf);
  return ESP_OK;
}

static esp_err_t onModelsGet(httpd_req_t *r) {
  addCors(r);
  deskbot_cfg_t c;
  if (gHooks.get_cfg) gHooks.get_cfg(&c);
  else config_load(&c);
  mem::PsString out;
  /* Never run the blocking model-list TLS fetch inside the single-threaded
     httpd task (it would freeze /api/status): serve the boot-time cache. */
  if (!ai_models_cached(&c, out)) {
    httpd_resp_set_status(r, "500 Internal Server Error");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"ok\":false}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_send(r, out.c_str(), out.size());
  return ESP_OK;
}

static esp_err_t onModelPost(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 512, &ok);
  if (!ok) return bodyError(r);
  std::string prov = getParam(body, "provider");
  std::string mod  = getParam(body, "model");
  std::string vis  = getParam(body, "vis_model");
  if (prov != "groq" && prov != "gemini") prov = "auto";
  if (mod.size() > 63) mod.resize(63);
  if (vis.size() > 63) vis.resize(63);
  if (gHooks.set_model) {
    gHooks.set_model(prov.c_str(), mod.c_str(), vis.c_str());
  } else {
    config_set_str("aiprov", prov.c_str());
    config_set_str("aimodel", mod == "auto" ? "" : mod.c_str());
    config_set_str("vismodel", vis == "auto" ? "" : vis.c_str());
  }
  std::string out = "{\"ok\":true,\"provider\":\"" + jsonEsc(prov.c_str()) +
                    "\",\"model\":\"" + jsonEsc(mod == "auto" ? "" : mod.c_str()) +
                    "\",\"vis_model\":\"" + jsonEsc(vis == "auto" ? "" : vis.c_str()) + "\"}";
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_send(r, out.c_str(), out.size());
  return ESP_OK;
}

static esp_err_t onCamModePost(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 256, &ok);
  if (!ok) return bodyError(r);
  int mode = getIntParam(body, "mode", cam_get_mode());
  if (mode < 0 || mode > 2) mode = 0;
  if (gHooks.set_cam_mode) {
    gHooks.set_cam_mode(mode);
  } else {
    config_set_int("cammode", mode);
    cam_set_mode(mode);
  }
  char buf[48];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"mode\":%d}", mode);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, buf);
  return ESP_OK;
}

/* Machine-readable health snapshot: everything an external monitor needs in one
   flat JSON object, built by the host-tested formatter (telemetry.h). */
static esp_err_t onTelemetry(httpd_req_t *r) {
  addCors(r);
  telemetry_t t = {};
  if (gHooks.get_telemetry) gHooks.get_telemetry(&t);
  char buf[1024];
  telemetry_json(&t, buf, sizeof(buf));
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_sendstr(r, buf);
  return ESP_OK;
}

static esp_err_t onBrightness(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 256, &ok);
  if (!ok) return bodyError(r);
  float fv = getFloatParam(body, "value", -1.0f);
  int v = -1;
  if (std::isfinite(fv) && fv >= 0.0f && fv <= 100.0f) v = (int)fv;
  if (v < 0 || v > 100) {
    httpd_resp_set_status(r, "400 Bad Request");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"value 0..100\"}");
    return ESP_OK;
  }
  if (gHooks.set_brightness) gHooks.set_brightness(v);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t onEyes(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 512, &ok);
  if (!ok) return bodyError(r);
  deskbot_eyes_cfg_t ec = {0.0f, 0.0f, 1.0f, 1.0f, 1.0f, true, false};
  ec.gx      = getFloatParam(body, "gx", 0.0f);
  ec.gy      = getFloatParam(body, "gy", 0.0f);
  ec.scale   = getFloatParam(body, "scale", 1.0f);
  ec.breath  = getFloatParam(body, "breath", 1.0f);
  ec.blink   = getFloatParam(body, "blink", 1.0f);
  ec.spark   = getBoolParam(body, "spark", true);
  ec.compact = getBoolParam(body, "compact", false);
  if (!std::isfinite(ec.gx)) ec.gx = 0.0f;
  if (!std::isfinite(ec.gy)) ec.gy = 0.0f;
  if (!std::isfinite(ec.scale)) ec.scale = 1.0f;
  if (!std::isfinite(ec.breath)) ec.breath = 1.0f;
  if (!std::isfinite(ec.blink)) ec.blink = 1.0f;
  if (gHooks.set_eyes) gHooks.set_eyes(&ec);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

/* ---- MQTT remote control settings (password is write-only) ---- */
static esp_err_t onRemoteGet(httpd_req_t *r) {
  addCors(r);
  char buf[1024];
  if (!remote_status_json(buf, sizeof(buf))) {
    httpd_resp_set_status(r, "500 Internal Server Error");
    httpd_resp_set_type(r, "application/json; charset=utf-8");
    httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"status too large\"}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_sendstr(r, buf);
  return ESP_OK;
}

static esp_err_t onRemotePost(httpd_req_t *r) {
  addCors(r);
  bool ok = false;
  std::string body = readBody(r, 1024, &ok);
  if (!ok) return bodyError(r);
  std::string host = getParam(body, "host");
  std::string user = getParam(body, "user");
  std::string pass = getParam(body, "password");
  std::string dev  = getParam(body, "device_id");
  bool enabled = getBoolParam(body, "enabled", false);
  char err[64] = {0};
  ESP_LOGI(TAG, "API /api/remote: %s host=%s dev=%s", enabled ? "on" : "off", host.c_str(), dev.c_str());
  if (!remote_save(host.c_str(), user.c_str(), pass.c_str(), dev.c_str(), enabled, err, sizeof(err))) {
    httpd_resp_set_status(r, "400 Bad Request");
    httpd_resp_set_type(r, "application/json; charset=utf-8");
    std::string out = std::string("{\"ok\":false,\"error\":\"") + jsonEsc(err) + "\"}";
    httpd_resp_send(r, out.c_str(), out.size());
    return ESP_OK;
  }
  char buf[1024];
  if (!remote_status_json(buf, sizeof(buf)) || buf[0] != '{') {
    httpd_resp_set_type(r, "application/json");
    httpd_resp_sendstr(r, "{\"ok\":true}");
    return ESP_OK;
  }
  std::string out = std::string("{\"ok\":true,") + (buf + 1);
  httpd_resp_set_type(r, "application/json; charset=utf-8");
  httpd_resp_send(r, out.c_str(), out.size());
  return ESP_OK;
}

static esp_err_t onReboot(httpd_req_t *r) {
  addCors(r);
  if (!scheduleReboot(400)) {
    httpd_resp_set_status(r, "503 Service Unavailable");
    httpd_resp_sendstr(r, "{\"ok\":false,\"error\":\"reboot task unavailable\"}");
    return ESP_OK;
  }
  httpd_resp_set_type(r, "application/json");
  httpd_resp_sendstr(r, "{\"ok\":true}");
  return ESP_OK;
}

static esp_err_t thermal_handler(httpd_req_t *req) {
  addCors(req);   /* Cache-Control: no-store (live sensor reading) */
  char buf[160];
  float soc_c = thermal_soc_celsius();
  if (std::isfinite(soc_c)) {
    snprintf(buf, sizeof(buf),
             "{\"state\":\"%s\",\"soc_c\":%.2f,\"active_ms_60s\":%lu}",
             thermal_state_name(thermal_state()),
             (double)soc_c,
             (unsigned long)thermal_cam_active_ms_recent());
  } else {
    snprintf(buf, sizeof(buf),
             "{\"state\":\"%s\",\"soc_c\":null,\"active_ms_60s\":%lu}",
             thermal_state_name(thermal_state()),
             (unsigned long)thermal_cam_active_ms_recent());
  }
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, buf);
}

/* Rejects state-changing requests that a browser sent from another origin
   (CSRF). The panel itself is same-origin, so its Origin always matches Host. */
static bool crossSiteBlocked(httpd_req_t *req) {
  char site[16] = {0};
  esp_err_t se = httpd_req_get_hdr_value_str(req, "Sec-Fetch-Site", site, sizeof site);
  if (se == ESP_ERR_HTTPD_RESULT_TRUNC) return true;   /* oversized/unknown: fail closed */
  if (se == ESP_OK && strcmp(site, "cross-site") == 0) return true;
  char origin[128] = {0};
  esp_err_t oe = httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof origin);
  if (oe == ESP_ERR_HTTPD_RESULT_TRUNC) return true;   /* oversized Origin: never trust it */
  if (oe != ESP_OK) return false;
  char host[128] = {0};
  httpd_req_get_hdr_value_str(req, "Host", host, sizeof host);
  return !origin_host_ok(origin, host);
}

static std::atomic<bool> s_ota_in_progress{false};
/* Wrong-password lockouts (ota_auth.h). httpd runs every handler in one task,
   so plain ints are safe here; no mutex needed. */
static auth_lock_t s_otaAuthLock;   /* bad X-OTA-Token attempts  -> 5/10 min = 60 s lock */
static auth_lock_t s_webAuthLock;   /* bad panel Basic-auth tries -> 8/10 min = 30 s lock */

/* Reads a whole NVS string, whatever its length. nvs_get_str() fails with
   ESP_ERR_NVS_INVALID_LENGTH when the caller's buffer is too small; treating
   that as "key missing" used to disable the panel password (open panel) and
   block OTA at the same time for long values. */
static bool read_nvs_str(const char *key, std::string &out) {
  out.clear();
  if (!key || !key[0]) return false;
  nvs_handle_t h;
  if (nvs_open("deskbot", NVS_READONLY, &h) != ESP_OK) return false;
  size_t n = 0;
  bool ok = false;
  if (nvs_get_str(h, key, nullptr, &n) == ESP_OK && n > 0 && n <= 4096) {
    std::string tmp(n, '\0');
    size_t got = n;
    if (nvs_get_str(h, key, &tmp[0], &got) == ESP_OK) {
      tmp.resize(strlen(tmp.c_str()));
      out.swap(tmp);
      ok = true;
    }
  }
  nvs_close(h);
  return ok;
}

static bool nvs_str_present(const char *key) {
  nvs_handle_t h;
  if (!key || !key[0]) return false;
  /* If NVS cannot even be opened we cannot prove the password is absent:
     fail closed, otherwise a storage fault would silently unlock the panel. */
  if (nvs_open("deskbot", NVS_READONLY, &h) != ESP_OK) return true;
  size_t n = 0;
  bool present = (nvs_get_str(h, key, nullptr, &n) == ESP_OK && n > 0);
  nvs_close(h);
  return present;
}

/* ---- OTA authorisation uses the real panel password (NVS "webpin") ---- */
static bool load_panel_pin(char *out, size_t cap) {
  if (!out || cap < 2) return false;
  out[0] = '\0';
  std::string pin;
  if (!read_nvs_str("webpin", pin) || pin.size() >= cap) return false;
  snprintf(out, cap, "%s", pin.c_str());
  return out[0] != '\0';
}


static esp_err_t send_status(httpd_req_t *req, const char *code, const char *msg) {
  httpd_resp_set_status(req, code);
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_send(req, msg, HTTPD_RESP_USE_STRLEN);
  return ESP_OK;
}

static esp_err_t ota_handler(httpd_req_t *req) {
  bool expected = false;
  if (!s_ota_in_progress.compare_exchange_strong(expected, true)) {
    return send_status(req, "409 Conflict", "OTA already in progress");
  }
  const size_t CHUNK = 4096;
  esp_err_t    result   = ESP_FAIL;
  const char  *err_msg  = NULL;
  const char  *err_code = "500 Internal Server Error";
  void        *handle   = NULL;
  uint8_t     *buf      = NULL;
  char         tok[160] = {0};
  char         pin[CFG_STR_MAX] = {0};
  size_t       clen     = 0;
  size_t       received = 0;
  int64_t      otaDeadline = 0;
  int64_t      lastProgressAt = 0;

  if (crossSiteBlocked(req)) {
    err_msg  = "cross-origin upload refused";
    err_code = "403 Forbidden";
    goto cleanup;
  }
  {
    char host[128] = {0};
    esp_err_t he = httpd_req_get_hdr_value_str(req, "Host", host, sizeof host);
    if (he == ESP_ERR_HTTPD_RESULT_TRUNC || (he == ESP_OK && !host_allowed(host))) {
      err_msg  = "host not allowed";
      err_code = "403 Forbidden";
      goto cleanup;
    }
  }
  {
    /* Online brute-force guard: a wrong token is constant-time compared but
       still unlimited in rate; after 5 misses in 10 min the route cools down. */
    long long nowMs = esp_timer_get_time() / 1000;
    if (auth_lock_active(s_otaAuthLock, nowMs)) {
      err_msg  = "too many failed OTA attempts; wait for the lockout to expire";
      err_code = "429 Too Many Requests";
      goto cleanup;
    }
  }
  if (httpd_req_get_hdr_value_str(req, "X-OTA-Token", tok, sizeof(tok)) != ESP_OK || !tok[0]) {
    err_msg  = "missing token (X-OTA-Token = panel password)";
    err_code = "401 Unauthorized";
    goto cleanup;
  }
  if (!load_panel_pin(pin, sizeof(pin))) {
    err_msg  = "panel password not set: open /config and set one (min 8 chars) before OTA";
    err_code = "403 Forbidden";
    goto cleanup;
  }
  if (panel_pin_is_weak(pin)) {
    err_msg  = "panel password too weak (min 8 chars, not a default): change it in /config";
    err_code = "403 Forbidden";
    goto cleanup;
  }
  if (!secure_equals(tok, pin)) {
    auth_lock_fail(s_otaAuthLock, esp_timer_get_time() / 1000, 5, 10 * 60 * 1000LL, 60 * 1000LL);
    err_msg  = "bad token";
    err_code = "401 Unauthorized";
    goto cleanup;
  }
  auth_lock_reset(s_otaAuthLock);
  ESP_LOGI(TAG, "OTA authorised (panel password)");
  if (req->content_len <= 0 || (size_t)req->content_len > (size_t)4 * 1024 * 1024) {
    err_msg = "bad content length";
    goto cleanup;
  }
  clen = (size_t)req->content_len;
  if (ota_begin(clen, &handle) != ESP_OK) {
    err_msg = "ota_begin failed";
    handle = NULL;
    goto cleanup;
  }
  buf = (uint8_t *)heap_caps_malloc(CHUNK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!buf) buf = (uint8_t *)heap_caps_malloc(CHUNK, MALLOC_CAP_8BIT);   /* no/full PSRAM must not break OTA */
  if (!buf) {
    err_msg = "no memory for OTA buffer";
    goto cleanup;
  }
  /* A client that stalls mid-upload used to keep this handler (and the OTA
     lock) busy forever: after 4 minutes without progress the slot is released. */
  otaDeadline    = esp_timer_get_time() / 1000 + 240000;   /* 4 min hard cap; the 20 s no-progress rule catches stalls */
  lastProgressAt = esp_timer_get_time() / 1000;
  while (received < clen) {
    vTaskDelay(1);
    int64_t nowUs = esp_timer_get_time() / 1000;
    if (nowUs > otaDeadline) {                     /* hard cap, even for a trickle */
      err_msg  = "upload deadline exceeded";
      err_code = "408 Request Timeout";
      goto cleanup;
    }
    size_t to_read = (clen - received) < CHUNK ? (clen - received) : CHUNK;
    int r = httpd_req_recv(req, (char *)buf, to_read);
    if (r == HTTPD_SOCK_ERR_TIMEOUT) {
      int64_t stalledAt = esp_timer_get_time() / 1000;
      if (stalledAt - lastProgressAt > 20000) {
        err_msg  = "upload stalled";
        err_code = "408 Request Timeout";
        goto cleanup;
      }
      continue;                                   /* slow client: keep the connection */
    }
    if (r <= 0) { err_msg = "recv failed"; goto cleanup; }
    if (ota_write(handle, buf, (size_t)r) != ESP_OK) {
      err_msg = "write failed";
      goto cleanup;
    }
    received += (size_t)r;
    lastProgressAt = esp_timer_get_time() / 1000;
  }
  if (received != clen) {
    err_msg = "incomplete upload";
    goto cleanup;
  }
  if (ota_finish(handle) != ESP_OK) {
    handle = NULL;
    err_msg = "finish failed";
    goto cleanup;
  }
  handle = NULL;
  result = ESP_OK;

cleanup:
  if (handle) ota_abort(handle);
  if (buf)    heap_caps_free(buf);
  if (result == ESP_OK) {
    /* Keep the OTA lock held until the reboot: releasing it in the 500 ms
       window let a second upload overwrite the *running* slot (after
       set_boot_partition, "next" is the current app). */
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true,\"rebooting\":true}");
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
  }
  s_ota_in_progress.store(false);
  return send_status(req, err_code, err_msg ? err_msg : "OTA failed");
}

static std::string gWebAuthB64;
static bool gWebAuthReady = false;
static SemaphoreHandle_t s_authMux = NULL;
static std::string wpB64(const std::string &in) {
  return b64::encode<std::string>((const uint8_t *)in.data(), in.size());
}
static void loadWebAuthImpl() {
  std::string next = "!";
  bool ready = false;
  std::string user;
  std::string pin;
  const bool haveUser = read_nvs_str("webuser", user);
  const bool havePin = read_nvs_str("webpin", pin);
  if (haveUser && havePin && panel_login_valid(user.c_str(), pin.c_str())) {
    next = wpB64(user + ":" + pin);
    ready = true;
  } else if (nvs_str_present("webuser") || nvs_str_present("webpin")) {
    ESP_LOGE(TAG, "web credentials unreadable; panel stays locked");
  } else {
    ESP_LOGW(TAG, "web credentials not configured; panel stays locked");
  }
  if (!s_authMux) s_authMux = xSemaphoreCreateMutex();
  MutexGuard lock(s_authMux);
  gWebAuthB64.swap(next);
  gWebAuthReady = ready;
}

static void loadWebAuth() {
  bool loaded = false;
  try {
    loadWebAuthImpl();
    loaded = gWebAuthReady;
  } catch (const std::bad_alloc &) {
    ESP_LOGE(TAG, "web credentials: insufficient memory; panel stays locked");
  } catch (...) {
    ESP_LOGE(TAG, "web credentials: loading failed; panel stays locked");
  }
  if (!s_authMux) s_authMux = xSemaphoreCreateMutex();
  MutexGuard lock(s_authMux);
  if (!loaded) {
    gWebAuthB64.clear();
    gWebAuthReady = false;
  }
}

static esp_err_t authTrampoline(httpd_req_t *req) {
  /* every route, GET included: a rebound domain must not read photos or status */
  char host[128] = {0};
  esp_err_t he = httpd_req_get_hdr_value_str(req, "Host", host, sizeof host);
  if (he == ESP_ERR_HTTPD_RESULT_TRUNC || (he == ESP_OK && !host_allowed(host))) {
    httpd_resp_set_status(req, "403 Forbidden");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Deschide panoul cu http://deskbot.local sau cu adresa IP.");
    return ESP_OK;
  }
  if (req->method != HTTP_GET && crossSiteBlocked(req)) {
    httpd_resp_set_status(req, "403 Forbidden");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "Cerere din alta origine (CSRF) refuzata.");
    return ESP_OK;
  }
  if (auth_lock_active(s_webAuthLock, esp_timer_get_time() / 1000)) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_sendstr(req, "Prea multe parole gresite; incearca peste 30 de secunde.");
    return ESP_OK;
  }
  char expected[512] = {0};
  bool ready = false;
  {
    MutexGuard lock(s_authMux);
    snprintf(expected, sizeof(expected), "%s", gWebAuthB64.c_str());
    ready = gWebAuthReady;
  }
  char hdr[512] = {0};
  const bool ok = ready &&
                  httpd_req_get_hdr_value_str(req, "Authorization", hdr, sizeof hdr) == ESP_OK &&
                  strncmp(hdr, "Basic ", 6) == 0 && secure_equals(hdr + 6, expected);
  if (!ok) {
    if (hdr[0] != '\0')
      auth_lock_fail(s_webAuthLock, esp_timer_get_time() / 1000, 8, 10 * 60 * 1000LL, 30 * 1000LL);
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"Deskbot\"");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_sendstr(req, "Autentificare necesara");
    return ESP_OK;
  }
  auth_lock_reset(s_webAuthLock);
  try {
    return ((esp_err_t (*)(httpd_req_t *))req->user_ctx)(req);
  } catch (const std::bad_alloc &) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_sendstr(req, "Memorie insuficienta");
    return ESP_OK;
  } catch (...) {
    httpd_resp_set_status(req, "500 Internal Server Error");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_sendstr(req, "Eroare interna");
    return ESP_OK;
  }
}

static void reg(const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
  httpd_uri_t u = {};
  u.uri = uri;
  u.method = method;
  bool open = strcmp(uri, "/license") == 0;
  u.handler = open ? handler : authTrampoline;
  u.user_ctx = (void *)handler;
  httpd_register_uri_handler(gSrv, &u);
}

bool webserver_start(const deskbot_web_hooks_t *hooks) {
  if (gSrv) return true;
  if (!s_authMux) s_authMux = xSemaphoreCreateMutex();
  if (!s_camJobMux) s_camJobMux = xSemaphoreCreateMutex();
  if (hooks) gHooks = *hooks;
  loadWebAuth();
  httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
  hc.server_port = 80;
  hc.max_uri_handlers = 32;
  /* TLS for /api/models runs inside this task: 10 KB was too tight for the
     mbedTLS handshake on top of the HTTP parser. */
  hc.stack_size = 16384;
  /* Each open HTTP keep-alive socket holds internal LWIP buffers. The panel
     needs one or two; four leaves room for OTA plus a second browser tab
     without starving the internal heap. */
  hc.max_open_sockets = 4;
  hc.lru_purge_enable = true;
  hc.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&gSrv, &hc) != ESP_OK) {
    ESP_LOGE(TAG, "Nu pot porni serverul web pe portul 80");
    gSrv = nullptr;
    return false;
  }
  reg("/", HTTP_GET, onRoot);
  reg("/config", HTTP_GET, onConfig);
  reg("/save", HTTP_POST, onSave);
  reg("/license", HTTP_GET, onLicense);
  reg("/api/status", HTTP_GET, onStatus);
  reg("/api/config", HTTP_GET, onConfigJson);
  reg("/api/models", HTTP_GET, onModelsGet);
  reg("/api/model", HTTP_POST, onModelPost);
  reg("/api/mood", HTTP_POST, onMood);
  reg("/api/say", HTTP_POST, onSay);
  reg("/api/wake", HTTP_POST, onWake);
  reg("/api/show-ip", HTTP_POST, onShowIp);
  reg("/api/anim", HTTP_POST, onAnim);
  reg("/api/chat", HTTP_POST, onChat);
  reg("/api/cam", HTTP_GET, onCam);
  reg("/api/cam-flip", HTTP_GET, onCamFlipGet);
  reg("/api/cam-flip", HTTP_POST, onCamFlipPost);
  reg("/api/cam-mode", HTTP_POST, onCamModePost);
  reg("/api/telemetry", HTTP_GET, onTelemetry);
  reg("/api/brightness", HTTP_POST, onBrightness);
  reg("/api/thermal", HTTP_GET, thermal_handler);
  reg("/api/ota", HTTP_POST, ota_handler);
  reg("/api/eyes", HTTP_POST, onEyes);
  reg("/api/time", HTTP_POST, onTimePost);
  reg("/api/remote", HTTP_GET, onRemoteGet);
  reg("/api/remote", HTTP_POST, onRemotePost);
  reg("/api/reboot", HTTP_POST, onReboot);
  reg("/api/*", HTTP_OPTIONS, onOptions);

  char ipbuf[24] = {0};
  net_ip(ipbuf, sizeof(ipbuf));
  ESP_LOGI(TAG, "Server web activ permanent: http://%s | http://%s.local", ipbuf, DESKBOT_HOSTNAME);
  return true;
}

void webserver_stop(void) {
  if (gSrv) {
    httpd_stop(gSrv);
    gSrv = nullptr;
  }
}

bool webserver_running(void) {
  return gSrv != nullptr;
}
