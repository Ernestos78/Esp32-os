// SPDX-License-Identifier: GPL-3.0-or-later
// remote.cpp — MQTT over TLS client (esp-mqtt) for Deskbot remote control.
//
// Memory rules (a second TLS session must never crash the robot):
//   - off by default: no client, no task, no TLS until the user enables it;
//   - one persistent client (no create/destroy loop); auto-reconnect is off and
//     the UI loop reconnects with backoff (10 s .. 120 s);
//   - AI requests have priority: before an AI request starts, and while one is
//     running, MQTT is stopped when free internal RAM is below the AI threshold;
//     without an AI request it is stopped below the normal threshold;
//   - small buffers (1 KB), QoS 1, keepalive 60 s, LWT for the online state;
//   - certificates come from the ESP-IDF bundle (CN/hostname check on).
#include "remote.h"
#include "config.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_crt_bundle.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "mqtt_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <atomic>
#include <string>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

namespace {

const char *TAG = "remote";

/* Internal DRAM thresholds (bytes). Normal operation needs a bit less than an
   AI request: while an AI request is in flight MQTT only stays connected when
   there is clearly enough room for both TLS sessions. Tune on hardware with
   /api/telemetry; the panel shows free_heap/largest_heap and the reason. */
const size_t kHeapFreeNormal  = 44 * 1024;
const size_t kHeapBlockNormal = 28 * 1024;
const size_t kHeapFreeAi      = 68 * 1024;
const size_t kHeapBlockAi     = 48 * 1024;

/* Reconnect backoff: 10, 20, 40, 80, 120 s. */
const uint32_t kConnectDelayMs[] = {10000, 20000, 40000, 80000, 120000};
const int kConnectDelayCount = (int)(sizeof(kConnectDelayMs) / sizeof(kConnectDelayMs[0]));
const uint32_t kStartTimeoutMs = 20000;   /* handshake watchdog */
const uint32_t kBootDelayMs    = 15000;   /* let boot AI model probe finish first */

const int kMqttBufSize   = 1024;
const int kMqttTaskStack = 9216;
const int kMqttTimeoutMs = 5000;

enum class State {
  Disabled = 0, NoConfig, Starting, NoNet, NoTime,
  Connecting, Online, Backoff, PausedAi, PausedRam, Auth, Error,
};

struct Cfg {
  bool enabled;
  char host[remote::kMaxHostBytes + 1];
  char user[remote::kMaxUserBytes + 1];
  char pass[remote::kMaxPassBytes + 1];
  char device[remote::kMaxDeviceId + 1];
};

Cfg g_cfg;
remote::Topics g_topics;
bool g_configured = false;
char g_defaultDevice[remote::kMaxDeviceId + 1] = "";

/* g_lifeMux serialises the MQTT client lifecycle (UI tick / AI begin / save).
   g_mux guards the small shared state between the MQTT event task and the
   UI/HTTP tasks. Lock order is always g_lifeMux -> g_mux. */
SemaphoreHandle_t g_lifeMux = nullptr;
SemaphoreHandle_t g_mux = nullptr;

esp_mqtt_client_handle_t g_client = nullptr;
std::atomic<bool> g_connected{false};
std::atomic<bool> g_aiBusy{false};

/* shared state (g_mux) */
State g_state = State::Disabled;
char g_error[24] = "";
bool g_pending = false;
remote::Command g_pendingCmd;

/* owned by the UI task (no lock); g_bootAt is set once in remote_init */
uint32_t g_bootAt = 0;
uint32_t g_nextAttempt = 0;
uint32_t g_startedAt = 0;
int g_backoffIdx = 0;
bool g_prevConnected = false;

/* owned by the MQTT event task (reset only after the client is destroyed) */
remote::Dedupe g_dedupe;
remote::RateLimiter g_rate;
char g_willMsg[48] = "{\"online\":false,\"reason\":\"lost\"}";

inline void lock(SemaphoreHandle_t m) { if (m) xSemaphoreTake(m, portMAX_DELAY); }
inline void unlock(SemaphoreHandle_t m) { if (m) xSemaphoreGive(m); }

const char *stateName(State s) {
  switch (s) {
    case State::Disabled: return "disabled";
    case State::NoConfig: return "no_config";
    case State::Starting: return "starting";
    case State::NoNet: return "no_wifi";
    case State::NoTime: return "no_time";
    case State::Connecting: return "connecting";
    case State::Online: return "online";
    case State::Backoff: return "backoff";
    case State::PausedAi: return "paused_ai";
    case State::PausedRam: return "paused_ram";
    case State::Auth: return "auth";
    case State::Error: return "error";
  }
  return "error";
}

void setState(State s, const char *err = "") {
  lock(g_mux);
  g_state = s;
  snprintf(g_error, sizeof(g_error), "%s", err ? err : "");
  unlock(g_mux);
}

std::string jsonEsc(const char *s) {
  std::string o;
  if (!s) return o;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned char c = *p;
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) {
      char b[8];
      snprintf(b, sizeof(b), "\\u%04x", (unsigned)c);
      o += b;
    } else {
      o.push_back((char)c);
    }
  }
  return o;
}

bool trimCopy(const char *in, char *out, size_t cap) {
  if (!out || cap == 0) return false;
  out[0] = '\0';
  if (!in) return true;
  while (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n') in++;
  size_t n = strlen(in);
  while (n > 0 && (in[n - 1] == ' ' || in[n - 1] == '\t' || in[n - 1] == '\r' || in[n - 1] == '\n')) n--;
  if (n >= cap) return false;
  memcpy(out, in, n);
  out[n] = '\0';
  return true;
}

void defaultDeviceId(char *out, size_t cap) {
  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
    snprintf(out, cap, "deskbot-%02x%02x%02x", mac[3], mac[4], mac[5]);
  } else {
    snprintf(out, cap, "deskbot-000000");
  }
}

const char *cmdName(remote::CmdKind k) {
  switch (k) {
    case remote::CmdKind::Say: return "say";
    case remote::CmdKind::Mood: return "mood";
    case remote::CmdKind::Anim: return "anim";
    case remote::CmdKind::Chat: return "chat";
    case remote::CmdKind::AlarmSet: return "alarm";
    case remote::CmdKind::AlarmOff: return "alarm_off";
    default: return "?";
  }
}

/* ---- MQTT event task ----------------------------------------------------- */

void replyError(esp_mqtt_client_handle_t c, const char *id, const char *err) {
  if (!c || !id || !id[0]) return;
  char buf[256];
  remote::formatReply(buf, sizeof(buf), id, false, err, nullptr, nullptr);
  esp_mqtt_client_publish(c, g_topics.resp, buf, 0, 1, 0);
}

void onMqttData(const esp_mqtt_event_t *e) {
  /* Clean-session rule: retained commands are never executed (a retained
     "say"/"alarm" left on the broker must not replay on every subscribe). */
  if (e->retain) return;
  if (!e->topic || e->topic_len != (int)strlen(g_topics.cmd) ||
      strncmp(e->topic, g_topics.cmd, (size_t)e->topic_len) != 0) return;
  /* Fragmented (larger than the 1 KB buffer) or empty frames are dropped. */
  if (e->current_data_offset != 0 || e->data_len != e->total_data_len) return;
  if (!e->data || e->data_len <= 0 || e->data_len > (int)remote::kMaxMsgBytes) return;

  /* One rate-limit bucket for every frame that reached the command topic:
     a flood is cut off before JSON parsing or any reply. */
  uint32_t nowMs = (uint32_t)(esp_timer_get_time() / 1000);
  if (!g_rate.allow(nowMs)) return;

  remote::JMsg msg;
  if (remote::parseJson(e->data, (size_t)e->data_len, msg) != remote::JsonErr::Ok) return;

  remote::Command c;
  remote::CmdErr cerr = remote::CmdErr::None;
  long long nowSec = (long long)time(nullptr);
  bool ok = remote::parseCommand(msg, nowSec, c, &cerr);
  if (!ok) {
    /* Expired / too-far-future / unknown id frames stay silent (cmdErrReplyable
       is false for them). Schema mistakes get a small error reply, once per id. */
    if (remote::cmdErrReplyable(cerr) && remote::validCmdId(c.id) && !g_dedupe.seen(c.id)) {
      g_dedupe.remember(c.id);
      replyError(e->client, c.id, remote::cmdErrCode(cerr));
    }
    return;
  }
  if (g_dedupe.seen(c.id)) return;                 /* repeated by ID: drop */
  g_dedupe.remember(c.id);

  bool busy = false;
  lock(g_mux);
  if (g_pending) {
    busy = true;
  } else {
    g_pendingCmd = c;
    g_pending = true;
  }
  unlock(g_mux);
  if (busy) {
    replyError(e->client, c.id, "busy");
    return;
  }
  ESP_LOGI(TAG, "comanda %s id=%s", cmdName(c.kind), c.id);
}

void onMqttEvent(void *, esp_event_base_t, int32_t eventId, void *eventData) {
  esp_mqtt_event_t *e = (esp_mqtt_event_t *)eventData;
  if (!e) return;
  switch ((esp_mqtt_event_id_t)eventId) {
    case MQTT_EVENT_CONNECTED: {
      bool sp = e->session_present != 0;
      g_connected.store(true);
      lock(g_mux);
      g_state = State::Online;
      g_error[0] = '\0';
      unlock(g_mux);
      if (sp) ESP_LOGW(TAG, "broker a raportat session_present (clean session cerut)");
      esp_mqtt_client_subscribe_single(e->client, g_topics.cmd, 1);
      char st[48];
      remote::formatState(st, sizeof(st), true, nullptr);
      esp_mqtt_client_publish(e->client, g_topics.state, st, 0, 1, 1);
      ESP_LOGI(TAG, "MQTT conectat (%s)", g_topics.cmd);
      break;
    }
    case MQTT_EVENT_DISCONNECTED: {
      g_connected.store(false);
      lock(g_mux);
      if (g_state == State::Online || g_state == State::Connecting) g_state = State::Backoff;
      unlock(g_mux);
      break;
    }
    case MQTT_EVENT_ERROR: {
      g_connected.store(false);
      State ns = State::Error;
      const char *code = "net";
      esp_mqtt_error_codes_t *eh = e->error_handle;
      if (eh) {
        if (eh->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
          if (eh->connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME ||
              eh->connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED) {
            ns = State::Auth;
            code = "auth";
          } else {
            code = "refused";
          }
        } else if (eh->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
          if (eh->esp_tls_cert_verify_flags) code = "cert";
          else if (eh->esp_tls_last_esp_err) code = "tls";
          else code = "net";
        }
      }
      lock(g_mux);
      g_state = ns;
      snprintf(g_error, sizeof(g_error), "%s", code);
      unlock(g_mux);
      ESP_LOGW(TAG, "MQTT eroare: %s", code);
      break;
    }
    case MQTT_EVENT_DATA:
      onMqttData(e);
      break;
    default:
      break;
  }
}

/* ---- client lifecycle (called with g_lifeMux held) ----------------------- */

void stopClientLocked(const char *reason) {
  if (!g_client) return;
  if (g_connected.load()) {
    /* Retained offline state before an intentional disconnect: the broker
       does not publish the LWT on a clean disconnect. QoS 1 goes through the
       outbox; wait briefly (max 200 ms) for it to leave before DISCONNECT. */
    char st[64];
    remote::formatState(st, sizeof(st), false, reason);
    esp_mqtt_client_publish(g_client, g_topics.state, st, 0, 1, 1);
    for (int i = 0; i < 20 && esp_mqtt_client_get_outbox_size(g_client) > 0; i++) {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  g_connected.store(false);
  esp_mqtt_client_disconnect(g_client);
  esp_mqtt_client_stop(g_client);
  esp_mqtt_client_destroy(g_client);
  g_client = nullptr;
  g_prevConnected = false;
  g_nextAttempt = 0;
  g_startedAt = 0;
}

void scheduleRetry(uint32_t now) {
  int idx = g_backoffIdx;
  if (idx < 0) idx = 0;
  if (idx >= kConnectDelayCount) idx = kConnectDelayCount - 1;
  uint32_t delay = kConnectDelayMs[idx];
  if (g_backoffIdx < kConnectDelayCount - 1) g_backoffIdx++;
  g_nextAttempt = now + delay;
}

bool startClientLocked(uint32_t now) {
  char uri[128];
  snprintf(uri, sizeof(uri), "mqtts://%s:%d", g_cfg.host, remote::kPort);
  char clientId[48];
  snprintf(clientId, sizeof(clientId), "deskbot-%s", g_cfg.device);

  esp_mqtt_client_config_t mc = {};
  mc.broker.address.uri = uri;
  /* Verify the broker certificate against the ESP-IDF bundle; keep the
     hostname/common-name check enabled (never skip it). */
  mc.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
  mc.broker.verification.skip_cert_common_name_check = false;
  mc.credentials.client_id = clientId;
  mc.credentials.username = g_cfg.user;
  mc.credentials.authentication.password = g_cfg.pass;
  /* Clean session: the broker keeps no subscriptions or queued commands. */
  mc.session.disable_clean_session = false;
  mc.session.keepalive = 60;
  mc.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
  mc.session.last_will.topic = g_topics.state;
  mc.session.last_will.msg = g_willMsg;
  mc.session.last_will.msg_len = (int)strlen(g_willMsg);
  mc.session.last_will.qos = 1;
  mc.session.last_will.retain = 1;
  /* No automatic reconnect loop: remote_tick() retries with backoff, only
     when WiFi/clock/RAM allow it. */
  mc.network.disable_auto_reconnect = true;
  mc.network.timeout_ms = kMqttTimeoutMs;
  mc.task.priority = 1;
  mc.task.stack_size = kMqttTaskStack;
  mc.buffer.size = kMqttBufSize;
  mc.buffer.out_size = kMqttBufSize;
  mc.outbox.limit = 2048;

  esp_mqtt_client_handle_t c = esp_mqtt_client_init(&mc);
  if (!c) {
    ESP_LOGE(TAG, "esp_mqtt_client_init a esuat");
    return false;
  }
  if (esp_mqtt_client_register_event(c, MQTT_EVENT_ANY, onMqttEvent, nullptr) != ESP_OK) {
    esp_mqtt_client_destroy(c);
    ESP_LOGE(TAG, "esp_mqtt_client_register_event a esuat");
    return false;
  }
  if (esp_mqtt_client_start(c) != ESP_OK) {
    esp_mqtt_client_destroy(c);
    ESP_LOGE(TAG, "esp_mqtt_client_start a esuat");
    return false;
  }
  g_client = c;
  g_connected.store(false);
  g_prevConnected = false;
  g_backoffIdx = 0;
  g_nextAttempt = 0;
  g_startedAt = now;
  setState(State::Connecting);
  ESP_LOGI(TAG, "MQTT pornit: %s (client %s)", uri, clientId);
  return true;
}

bool heapAllowsMqtt(bool aiBusy, size_t *freeOut = nullptr, size_t *blockOut = nullptr) {
  size_t hf = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  size_t hb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  if (freeOut) *freeOut = hf;
  if (blockOut) *blockOut = hb;
  if (aiBusy) return hf >= kHeapFreeAi && hb >= kHeapBlockAi;
  return hf >= kHeapFreeNormal && hb >= kHeapBlockNormal;
}

}  // namespace

/* ---- public API ---------------------------------------------------------- */

void remote_init(void) {
  if (!g_lifeMux) g_lifeMux = xSemaphoreCreateMutex();
  if (!g_mux) g_mux = xSemaphoreCreateMutex();
  lock(g_lifeMux);
  defaultDeviceId(g_defaultDevice, sizeof(g_defaultDevice));

  memset(&g_cfg, 0, sizeof(g_cfg));
  g_cfg.enabled = config_get_int("mq_on", 0) != 0;
  config_get_str("mq_host", g_cfg.host, sizeof(g_cfg.host), "");
  if (g_cfg.host[0] && !remote::validHost(g_cfg.host)) g_cfg.host[0] = '\0';
  config_get_str("mq_user", g_cfg.user, sizeof(g_cfg.user), "");
  if (g_cfg.user[0] && !remote::validUser(g_cfg.user)) g_cfg.user[0] = '\0';
  config_get_str("mq_pass", g_cfg.pass, sizeof(g_cfg.pass), "");
  if (g_cfg.pass[0] && !remote::validPass(g_cfg.pass)) g_cfg.pass[0] = '\0';
  config_get_str("mq_dev", g_cfg.device, sizeof(g_cfg.device), "");
  if (!remote::validDeviceId(g_cfg.device)) {
    snprintf(g_cfg.device, sizeof(g_cfg.device), "%s", g_defaultDevice);
  }
  g_configured = g_cfg.host[0] && g_cfg.user[0] && g_cfg.pass[0] && remote::validDeviceId(g_cfg.device);
  remote::buildTopics(g_cfg.device, g_topics);
  g_dedupe.clear();
  g_rate.reset();
  g_bootAt = (uint32_t)(esp_timer_get_time() / 1000);
  lock(g_mux);
  g_state = g_cfg.enabled ? (g_configured ? State::Backoff : State::NoConfig) : State::Disabled;
  g_error[0] = '\0';
  g_pending = false;
  unlock(g_mux);
  unlock(g_lifeMux);
  ESP_LOGI(TAG, "Telecomanda MQTT: %s (host=%s, dev=%s)",
           g_cfg.enabled ? "pornita" : "oprita",
           g_cfg.host[0] ? g_cfg.host : "-", g_cfg.device);
}

void remote_ai_begin(void) {
  g_aiBusy.store(true);
  lock(g_lifeMux);
  if (g_client) {
    size_t hf = 0, hb = 0;
    if (!heapAllowsMqtt(true, &hf, &hb)) {
      /* AI request has priority: free the MQTT TLS session before the AI
         handshake needs the same internal RAM. */
      stopClientLocked("ai_ram");
      setState(State::PausedAi, "ai_ram");
      ESP_LOGW(TAG, "MQTT oprit pentru cererea AI (RAM internă %u B, bloc %u B)",
               (unsigned)hf, (unsigned)hb);
    }
  }
  unlock(g_lifeMux);
}

void remote_tick(uint32_t now_ms, bool ai_busy, bool net_ok, bool time_ok) {
  g_aiBusy.store(ai_busy);
  lock(g_lifeMux);

  if (!g_cfg.enabled) {
    stopClientLocked("disabled");
    setState(State::Disabled);
    unlock(g_lifeMux);
    return;
  }
  if (!g_configured) {
    stopClientLocked("config");
    setState(State::NoConfig);
    unlock(g_lifeMux);
    return;
  }
  if (!net_ok) {
    stopClientLocked("no_wifi");
    setState(State::NoNet);
    unlock(g_lifeMux);
    return;
  }
  if (!time_ok) {
    /* TLS certificate validation needs the real date (SNTP). */
    stopClientLocked("no_time");
    setState(State::NoTime);
    unlock(g_lifeMux);
    return;
  }
  if ((uint32_t)(now_ms - g_bootAt) < kBootDelayMs) {
    /* Let the boot AI model probe finish without a second TLS handshake. */
    stopClientLocked("boot");
    setState(State::Starting);
    unlock(g_lifeMux);
    return;
  }

  size_t hf = 0, hb = 0;
  if (!heapAllowsMqtt(ai_busy, &hf, &hb)) {
    stopClientLocked(ai_busy ? "ai_ram" : "low_ram");
    setState(ai_busy ? State::PausedAi : State::PausedRam, ai_busy ? "ai_ram" : "low_ram");
    unlock(g_lifeMux);
    return;
  }

  if (!g_client) {
    if (g_nextAttempt != 0 && (int32_t)(now_ms - g_nextAttempt) < 0) {
      /* waiting out a start failure/backoff */
      unlock(g_lifeMux);
      return;
    }
    g_nextAttempt = 0;
    if (!startClientLocked(now_ms)) {
      g_nextAttempt = now_ms + 30000;
      setState(State::Error, "nomem");
    }
    unlock(g_lifeMux);
    return;
  }

  if (g_connected.load()) {
    g_prevConnected = true;
    g_nextAttempt = 0;
    g_backoffIdx = 0;
    unlock(g_lifeMux);
    return;
  }

  if (g_prevConnected) {
    /* connection just dropped: schedule the first retry (10 s) */
    g_prevConnected = false;
    g_backoffIdx = 0;
    scheduleRetry(now_ms);
    setState(State::Backoff);
    unlock(g_lifeMux);
    return;
  }

  State st;
  lock(g_mux);
  st = g_state;
  unlock(g_mux);

  /* An attempt is in flight: wait for CONNECTED / ERROR / DISCONNECTED, or cut
     it after the watchdog (the client's own network timeout is 5 s). */
  if (st == State::Connecting) {
    if ((uint32_t)(now_ms - g_startedAt) > kStartTimeoutMs) {
      esp_mqtt_client_disconnect(g_client);
      scheduleRetry(now_ms);
      setState(State::Backoff, "timeout");
    }
    unlock(g_lifeMux);
    return;
  }
  if (st == State::Online) setState(State::Backoff);

  if (g_nextAttempt == 0) {
    /* An error/auth event arrived while an attempt was in flight. */
    scheduleRetry(now_ms);
    unlock(g_lifeMux);
    return;
  }
  if ((int32_t)(now_ms - g_nextAttempt) >= 0) {
    g_nextAttempt = 0;
    g_startedAt = now_ms;
    if (esp_mqtt_client_reconnect(g_client) == ESP_OK) {
      setState(State::Connecting);
    } else {
      /* The client is not waiting for a reconnect (for example its task
         already stopped). Drop it; the next retry starts a fresh client. */
      esp_mqtt_client_disconnect(g_client);
      esp_mqtt_client_stop(g_client);
      esp_mqtt_client_destroy(g_client);
      g_client = nullptr;
      g_connected.store(false);
      g_prevConnected = false;
      scheduleRetry(now_ms);
      setState(State::Backoff);
    }
  }
  unlock(g_lifeMux);
}

bool remote_poll_command(remote::Command *out) {
  if (!out) return false;
  bool has = false;
  lock(g_mux);
  if (g_pending) {
    *out = g_pendingCmd;
    g_pending = false;
    has = true;
  }
  unlock(g_mux);
  return has;
}

void remote_send_reply(const char *id, bool ok, const char *text, const char *mood, const char *error) {
  lock(g_lifeMux);
  if (g_client && g_connected.load()) {
    char buf[768];
    remote::formatReply(buf, sizeof(buf), id ? id : "", ok, error, text, mood);
    esp_mqtt_client_publish(g_client, g_topics.resp, buf, 0, 1, 0);
  }
  unlock(g_lifeMux);
}

bool remote_save(const char *host, const char *user, const char *pass,
                 const char *device_id, bool enabled, char *err, size_t errcap) {
  auto fail = [&](const char *code) {
    if (err && errcap) snprintf(err, errcap, "%s", code);
    return false;
  };
  char hb[remote::kMaxHostBytes + 1], ub[remote::kMaxUserBytes + 1], db[remote::kMaxDeviceId + 1];
  if (!trimCopy(host, hb, sizeof(hb)) || (hb[0] && !remote::validHost(hb))) {
    return fail("host invalid");
  }
  if (!trimCopy(user, ub, sizeof(ub))) return fail("user invalid");
  if (!trimCopy(device_id, db, sizeof(db))) return fail("device id invalid");

  lock(g_lifeMux);
  char pb[remote::kMaxPassBytes + 1];
  snprintf(pb, sizeof(pb), "%s", g_cfg.pass);
  bool passChanged = false;
  if (pass && pass[0]) {
    passChanged = true;
    if (strcmp(pass, "-") == 0) {
      pb[0] = '\0';
    } else {
      if (strlen(pass) > remote::kMaxPassBytes || !remote::validPass(pass)) {
        unlock(g_lifeMux);
        return fail("password invalid");
      }
      snprintf(pb, sizeof(pb), "%s", pass);
    }
  }
  if (pb[0] && !remote::validPass(pb)) {
    unlock(g_lifeMux);
    return fail("password invalid");
  }
  if (!db[0]) snprintf(db, sizeof(db), "%s", g_defaultDevice[0] ? g_defaultDevice : "deskbot-000000");

  remote::CfgErr ce = remote::validateConfig(enabled, hb, ub, pb[0] != '\0', db);
  if (ce != remote::CfgErr::Ok) {
    unlock(g_lifeMux);
    return fail(remote::cfgErrCode(ce));
  }

  /* Stop the old client before replacing topics/config (event task uses them). */
  stopClientLocked(enabled ? "config" : "disabled");
  g_dedupe.clear();
  g_rate.reset();

  memset(&g_cfg, 0, sizeof(g_cfg));
  g_cfg.enabled = enabled;
  snprintf(g_cfg.host, sizeof(g_cfg.host), "%s", hb);
  snprintf(g_cfg.user, sizeof(g_cfg.user), "%s", ub);
  snprintf(g_cfg.pass, sizeof(g_cfg.pass), "%s", pb);
  snprintf(g_cfg.device, sizeof(g_cfg.device), "%s", db);
  remote::buildTopics(g_cfg.device, g_topics);
  g_configured = g_cfg.host[0] && g_cfg.user[0] && g_cfg.pass[0] && remote::validDeviceId(g_cfg.device);
  g_backoffIdx = 0;
  g_nextAttempt = 0;
  g_startedAt = 0;
  g_prevConnected = false;
  if (!enabled) setState(State::Disabled);
  else if (!g_configured) setState(State::NoConfig);
  else setState(State::Backoff);

  /* Persist to NVS (batch; fall back to single writes when another task owns
     the batch, same pattern as main.cpp). */
  bool nvsOk = true;
  if (config_begin_batch()) {
    nvsOk = config_set_int_batch("mq_on", enabled ? 1 : 0) && nvsOk;
    nvsOk = config_set_str_batch("mq_host", hb) && nvsOk;
    nvsOk = config_set_str_batch("mq_user", ub) && nvsOk;
    nvsOk = config_set_str_batch("mq_dev", db) && nvsOk;
    if (passChanged) {
      if (pb[0]) nvsOk = config_set_str_batch("mq_pass", pb) && nvsOk;
      else nvsOk = config_erase_key("mq_pass") && nvsOk;
    }
    nvsOk = config_commit_batch() && nvsOk;
  } else {
    nvsOk = config_set_int("mq_on", enabled ? 1 : 0) && nvsOk;
    nvsOk = config_set_str("mq_host", hb) && nvsOk;
    nvsOk = config_set_str("mq_user", ub) && nvsOk;
    nvsOk = config_set_str("mq_dev", db) && nvsOk;
    if (passChanged) {
      if (pb[0]) nvsOk = config_set_str("mq_pass", pb) && nvsOk;
      else nvsOk = config_erase_key("mq_pass") && nvsOk;
    }
  }
  unlock(g_lifeMux);
  if (!nvsOk) return fail("nvs write failed");
  ESP_LOGI(TAG, "Telecomanda salvata: %s (host=%s, dev=%s)",
           enabled ? "pornita" : "oprita", hb[0] ? hb : "-", db);
  return true;
}

bool remote_status_json(char *out, size_t cap) {
  if (!out || cap == 0) return false;
  State st;
  char err[sizeof(g_error)];
  lock(g_mux);
  st = g_state;
  memcpy(err, g_error, sizeof(err));
  bool aiBusy = g_aiBusy.load();
  unlock(g_mux);

  lock(g_lifeMux);
  bool enabled = g_cfg.enabled;
  bool configured = g_configured;
  bool hasPass = g_cfg.pass[0] != '\0';
  char host[sizeof(g_cfg.host)], user[sizeof(g_cfg.user)], dev[sizeof(g_cfg.device)];
  memcpy(host, g_cfg.host, sizeof(host));
  memcpy(user, g_cfg.user, sizeof(user));
  memcpy(dev, g_cfg.device, sizeof(dev));
  remote::Topics t = g_topics;
  unlock(g_lifeMux);

  size_t hf = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  size_t hb = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  bool heapOk = aiBusy ? (hf >= kHeapFreeAi && hb >= kHeapBlockAi)
                       : (hf >= kHeapFreeNormal && hb >= kHeapBlockNormal);
  bool conn = g_connected.load();

  std::string j = "{";
  j += "\"enabled\":"; j += enabled ? "true" : "false";
  j += ",\"configured\":"; j += configured ? "true" : "false";
  j += ",\"host\":\"" + jsonEsc(host) + "\"";
  j += ",\"user\":\"" + jsonEsc(user) + "\"";
  j += ",\"has_pass\":"; j += hasPass ? "true" : "false";
  j += ",\"device_id\":\"" + jsonEsc(dev) + "\"";
  j += ",\"topics\":{\"cmd\":\"" + jsonEsc(t.cmd) + "\",\"state\":\"" + jsonEsc(t.state) +
       "\",\"resp\":\"" + jsonEsc(t.resp) + "\"}";
  j += ",\"state\":\"" + std::string(stateName(st)) + "\"";
  j += ",\"detail\":\"" + jsonEsc(err) + "\"";
  j += ",\"connected\":"; j += conn ? "true" : "false";
  j += ",\"ai_busy\":"; j += aiBusy ? "true" : "false";
  j += ",\"heap_ok\":"; j += heapOk ? "true" : "false";
  j += ",\"free_heap\":" + std::to_string((unsigned long)hf);
  j += ",\"largest_heap\":" + std::to_string((unsigned long)hb);
  j += ",\"port\":" + std::to_string(remote::kPort);
  j += "}";
  if (j.size() + 1 > cap) return false;
  memcpy(out, j.c_str(), j.size() + 1);
  return true;
}
