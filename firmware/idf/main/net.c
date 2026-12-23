// SPDX-License-Identifier: GPL-3.0-or-later
#include "net.h"
#include "config.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "mdns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#include <time.h>
#include <sys/time.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static const char *TAG = "net";
static EventGroupHandle_t eg = NULL;
static const int GOT_IP = BIT0;
static const int FAILED = BIT1;
static const int RETRY  = BIT2;   /* ask the background retry task to reconnect */
static volatile int lastReason = 0;
static volatile bool connected = false;
static volatile esp_ip4_addr_t ipAddr = {0};
static volatile esp_ip4_addr_t netmaskAddr = {0};
static bool inited = false;
static volatile bool wantRetry = false;
static int s_rssiCache = 0;
static int64_t s_rssiCacheAt = 0;
static bool sntpStarted = false;
static bool mdnsStarted = false;
static bool wifiHandlerAdded = false;
static bool ipHandlerAdded = false;
static esp_netif_t *staNetif = NULL;
static TaskHandle_t retryTaskHandle = NULL;

static void netRetryTask(void *arg) {
  (void)arg;
  for (;;) {
    xEventGroupWaitBits(eg, RETRY, pdTRUE, pdFALSE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(2000));
    if (!wantRetry || connected) continue;
    if (esp_wifi_connect() != ESP_OK && wantRetry && !connected && eg)
      xEventGroupSetBits(eg, RETRY);
  }
}

static void copy_str(char *dst, size_t cap, const char *src) {
  if (!cap) return;
  size_t n = src ? strlen(src) : 0;
  if (n >= cap) n = cap - 1;
  if (n > 0) memcpy(dst, src, n);
  dst[n] = '\0';
}

static void onEvent(void *arg, esp_event_base_t base, int32_t id, void *data) {
  (void)arg;
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    connected = false;
    s_rssiCacheAt = 0;
    wifi_event_sta_disconnected_t *d = (wifi_event_sta_disconnected_t *)data;
    lastReason = d ? d->reason : 0;
    if (wantRetry) {
      /* Never reconnect from the event callback itself: a failing AP used to
         produce an immediate retry storm, and one failed esp_wifi_connect()
         left the radio down until reboot. A small task retries with spacing. */
      if (retryTaskHandle && eg) xEventGroupSetBits(eg, RETRY);
      else esp_wifi_connect();
    } else if (eg) xEventGroupSetBits(eg, FAILED);
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ip_event_got_ip_t *d = (ip_event_got_ip_t *)data;
    if (!d) return;
    ipAddr = d->ip_info.ip;
    netmaskAddr = d->ip_info.netmask;
    connected = true;
    s_rssiCacheAt = 0;
    wantRetry = true;
    if (eg) {
      xEventGroupClearBits(eg, RETRY);
      xEventGroupSetBits(eg, GOT_IP);
    }
  }
}

void net_init(void) {
  if (inited) return;
  esp_err_t e;
  if (!eg) eg = xEventGroupCreate();
  if (!eg) { ESP_LOGE(TAG, "Nu pot crea event group"); return; }
  e = esp_netif_init();
  if (e == ESP_ERR_INVALID_STATE) e = ESP_OK;   /* already initialised by another module */
  if (e != ESP_OK) { ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(e)); return; }
  e = esp_event_loop_create_default();
  if (e == ESP_ERR_INVALID_STATE) e = ESP_OK;   /* another module already created it */
  if (e != ESP_OK) { ESP_LOGE(TAG, "esp_event_loop_create_default: %s", esp_err_to_name(e)); return; }
  if (!staNetif) {
    staNetif = esp_netif_create_default_wifi_sta();
    if (!staNetif) { ESP_LOGE(TAG, "esp_netif_create_default_wifi_sta a esuat"); return; }
    esp_netif_set_hostname(staNetif, DESKBOT_HOSTNAME);
  }
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  e = esp_wifi_init(&cfg);
  if (e == ESP_ERR_INVALID_STATE) e = ESP_OK;   /* retry after a partial init */
  if (e != ESP_OK) { ESP_LOGE(TAG, "esp_wifi_init: %s", esp_err_to_name(e)); return; }
  if (!wifiHandlerAdded) {
    e = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onEvent, NULL);
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) { ESP_LOGE(TAG, "register WIFI_EVENT: %s", esp_err_to_name(e)); return; }
    wifiHandlerAdded = true;
  }
  if (!ipHandlerAdded) {
    e = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onEvent, NULL);
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) { ESP_LOGE(TAG, "register IP_EVENT: %s", esp_err_to_name(e)); return; }
    ipHandlerAdded = true;
  }
  /* credentials already live in our "deskbot" NVS namespace; keeping a second
     copy in the WiFi driver's flash namespace only doubles wear and exposure.
     This must be set before esp_wifi_start(), where the driver may flush it. */
  e = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (e != ESP_OK) ESP_LOGW(TAG, "esp_wifi_set_storage: %s", esp_err_to_name(e));
  e = esp_wifi_set_mode(WIFI_MODE_STA);
  if (e == ESP_ERR_INVALID_STATE) e = ESP_OK;
  if (e != ESP_OK) { ESP_LOGE(TAG, "esp_wifi_set_mode: %s", esp_err_to_name(e)); return; }
  e = esp_wifi_start();
  if (e == ESP_ERR_INVALID_STATE) e = ESP_OK;
  if (e != ESP_OK) { ESP_LOGE(TAG, "esp_wifi_start: %s", esp_err_to_name(e)); return; }
  esp_wifi_set_max_tx_power(52);
  esp_wifi_set_ps(WIFI_PS_NONE);
  if (!retryTaskHandle &&
      xTaskCreate(netRetryTask, "netretry", 2048, NULL, 1, &retryTaskHandle) != pdPASS) {
    retryTaskHandle = NULL;
    ESP_LOGW(TAG, "fara task de reconectare; folosesc retry direct in event");
  }
  inited = true;
  ESP_LOGI(TAG, "WiFi stack inițializat");
}

static void reason_str(int r, char *out, size_t cap) {
  switch (r) {
    case WIFI_REASON_NO_AP_FOUND:
      copy_str(out, cap, "reteaua nu e vazuta (nume gresit sau e 5 GHz)");
      break;
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
      copy_str(out, cap, "parola WiFi gresita");
      break;
    default:
      snprintf(out, cap, "eroare WiFi (%d)", r);
      break;
  }
}

bool net_connect(const char *ssid, const char *pass, int timeoutMs, char *why, size_t whyCap) {
  net_init();
  /* Do not gate on `inited`: the setup portal deliberately brings the radio up
     manually when net_init() failed earlier, and then calls net_connect(). */
  if (!eg) {
    if (why && whyCap) copy_str(why, whyCap, "stiva WiFi indisponibila");
    return false;
  }
  if (!ssid || !ssid[0]) {
    if (why && whyCap) copy_str(why, whyCap, "SSID lipsa");
    return false;
  }
  wantRetry = false;
  connected = false;
  lastReason = 0;
  esp_wifi_disconnect();
  /* Let the STA_DISCONNECTED event drain (it sets FAILED because wantRetry is
     false here) before clearing the bits; otherwise the wait below could abort
     before the new credentials are even tried. A real disconnect event can take
     longer than 50 ms, so leave a generous window. */
  vTaskDelay(pdMS_TO_TICKS(300));
  xEventGroupClearBits(eg, GOT_IP | FAILED | RETRY);
  wifi_config_t wc;
  memset(&wc, 0, sizeof(wc));
  copy_str((char *)wc.sta.ssid, sizeof(wc.sta.ssid), ssid ? ssid : "");
  copy_str((char *)wc.sta.password, sizeof(wc.sta.password), pass ? pass : "");
  wc.sta.threshold.authmode = (pass && pass[0]) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
  wifi_mode_t curMode = WIFI_MODE_STA;
  esp_wifi_get_mode(&curMode);
  if (curMode == WIFI_MODE_AP) esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_err_t cfgErr = esp_wifi_set_config(WIFI_IF_STA, &wc);
  if (cfgErr != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_set_config: %s", esp_err_to_name(cfgErr));
    if (why && whyCap) copy_str(why, whyCap, "configurare WiFi respinsa");
    return false;
  }
  /* Clear again right before connecting: a late event from the old link must
     not be mistaken for the result of this attempt. */
  xEventGroupClearBits(eg, GOT_IP | FAILED | RETRY);
  if (esp_wifi_connect() != ESP_OK) {
    if (why && whyCap) copy_str(why, whyCap, "nu pot porni conectarea WiFi");
    return false;
  }
  EventBits_t b = xEventGroupWaitBits(eg, GOT_IP | FAILED, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeoutMs));
  if (b & GOT_IP) {
    if (why && whyCap) why[0] = '\0';
    char ipbuf[20];
    net_ip(ipbuf, sizeof(ipbuf));
    ESP_LOGI(TAG, "Conectat, IP: %s (http://%s.local)", ipbuf, DESKBOT_HOSTNAME);
    return true;
  }
  if (why && whyCap) {
    if (lastReason) reason_str(lastReason, why, whyCap);
    else copy_str(why, whyCap, "timeout la conectare (verifica 2.4 GHz)");
    ESP_LOGW(TAG, "WiFi esuat: %s", why);
  }
  return false;
}

bool net_connected(void) { return connected; }

void net_ip(char *out, size_t cap) {
  if (!out || !cap) return;
  snprintf(out, cap, IPSTR, IP2STR(&ipAddr));
}

int net_rssi(void) {
  if (!connected) return 0;
  /* The UI asks for this every frame; the Wi-Fi driver call is comparatively
     expensive, so a 2 s cache is plenty for an RSSI indicator. */
  int64_t now = esp_timer_get_time() / 1000;
  if (s_rssiCacheAt && now - s_rssiCacheAt < 2000) return s_rssiCache;
  wifi_ap_record_t ap;
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) s_rssiCache = ap.rssi;
  else s_rssiCache = 0;
  s_rssiCacheAt = now;
  return s_rssiCache;
}

void net_start_mdns(const char *hostname) {
  if (mdnsStarted) return;
  const char *hn = (hostname && hostname[0]) ? hostname : DESKBOT_HOSTNAME;
  esp_err_t err = mdns_init();
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "mDNS init esuat: %s", esp_err_to_name(err));
    return;
  }
  esp_err_t he = mdns_hostname_set(hn);
  if (he != ESP_OK) {
    ESP_LOGW(TAG, "mDNS hostname esuat: %s", esp_err_to_name(he));
    return;
  }
  mdns_instance_name_set("Deskbot ESP32-S3");
  mdns_txt_item_t txt[2] = {
    {"path", "/"},
    {"license", DESKBOT_LICENSE},
  };
  esp_err_t se = mdns_service_add("Deskbot Web", "_http", "_tcp", 80, txt, 2);
  if (se != ESP_OK) {
    ESP_LOGW(TAG, "mDNS service esuat: %s", esp_err_to_name(se));
    return;
  }
  mdnsStarted = true;
  ESP_LOGI(TAG, "mDNS activ: http://%s.local", hn);
}

void net_start_sntp(void) {
  if (sntpStarted) return;
  sntpStarted = true;
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  esp_err_t err = esp_netif_sntp_init(&sc);
  if (err != ESP_OK) {
    sntpStarted = false;
    ESP_LOGW(TAG, "SNTP init esuat: %s", esp_err_to_name(err));
  }
}

bool net_wait_time(int timeoutMs) {
  time_t now = time(NULL);
  if (now > 1700000000) return true;
  if (!sntpStarted) return false;          /* nothing to wait for before net_start_sntp() */
  esp_netif_sntp_sync_wait(pdMS_TO_TICKS(timeoutMs));
  return time(NULL) > 1700000000;
}

bool net_set_epoch(int64_t epochSec) {
  if (epochSec < 1700000000LL || epochSec > 4102444800LL) return false;
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  struct timeval tv;
  tv.tv_sec = (time_t)epochSec;
  tv.tv_usec = 0;
  if (settimeofday(&tv, NULL) != 0) return false;
  ESP_LOGI(TAG, "Ceas sincronizat local (epoch=%lld)", (long long)epochSec);
  return true;
}

bool net_time(int *h, int *m, int *day, int *mon, int *wday) {
  time_t now = time(NULL);
  if (now < 1700000000) return false;
  struct tm tm;
  localtime_r(&now, &tm);
  if (h) *h = tm.tm_hour;
  if (m) *m = tm.tm_min;
  if (day) *day = tm.tm_mday;
  if (mon) *mon = tm.tm_mon + 1;
  if (wday) *wday = tm.tm_wday;
  return true;
}

bool net_wol(const char *mac) {
  if (!mac || !mac[0]) {
    ESP_LOGW(TAG, "WoL: MAC lipsa");
    return false;
  }
  uint8_t m[6];
  int cnt = 0, hi = -1, digits = 0;
  bool bad = false;
  for (const char *p = mac; *p; p++) {
    char c = *p;
    int v = -1;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    if (v < 0) {
      /* only the usual MAC separators are allowed; junk used to be ignored */
      if ((c == ':' || c == '-' || c == '.' || c == ' ' || c == '\t') && hi < 0) continue;
      bad = true;
      break;
    }
    digits++;
    if (hi < 0) {
      hi = v;
    } else {
      if (cnt < 6) m[cnt++] = (uint8_t)((hi << 4) | v);
      hi = -1;
    }
  }
  if (bad || hi >= 0 || cnt != 6 || digits != 12) {
    ESP_LOGW(TAG, "WoL: MAC invalid '%s'", mac);
    return false;
  }
  uint8_t pkt[102];
  memset(pkt, 0xFF, 6);
  for (int i = 0; i < 16; i++) memcpy(pkt + 6 + i * 6, m, 6);
  int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s < 0) {
    ESP_LOGW(TAG, "WoL: socket UDP esuat");
    return false;
  }
  int bc = 1;
  setsockopt(s, SOL_SOCKET, SO_BROADCAST, &bc, sizeof(bc));

  uint32_t targets[2];
  int nTargets = 0;
  targets[nTargets++] = INADDR_BROADCAST;
  if (ipAddr.addr != 0 && netmaskAddr.addr != 0) {
    uint32_t subBc = (ipAddr.addr & netmaskAddr.addr) | (~netmaskAddr.addr);
    if (subBc != 0 && subBc != INADDR_BROADCAST) {
      targets[nTargets++] = subBc;
    }
  }
  const uint16_t ports[2] = {9, 7};
  int sentOk = 0;
  struct sockaddr_in dst;
  for (int round = 0; round < 2; round++) {
    for (int ti = 0; ti < nTargets; ti++) {
      for (int pi = 0; pi < 2; pi++) {
        memset(&dst, 0, sizeof(dst));
        dst.sin_family = AF_INET;
        dst.sin_port = htons(ports[pi]);
        dst.sin_addr.s_addr = targets[ti];
        if (sendto(s, pkt, sizeof(pkt), 0, (struct sockaddr *)&dst, sizeof(dst)) > 0) {
          sentOk++;
        }
      }
    }
  }
  close(s);
  if (sentOk > 0) {
    ESP_LOGI(TAG, "WoL trimis catre %s (%d pachete)", mac, sentOk);
    return true;
  }
  ESP_LOGW(TAG, "WoL: sendto esuat pentru %s", mac);
  return false;
}
