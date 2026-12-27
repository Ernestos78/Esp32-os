#include "ai.h"
#include "intent.h"
#include "textutil.h"
#include "net.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "cJSON.h"
#include "overlay.h"
#include "behavior.h"
#include "thermal.h"
#include "mem.h"
#include "confirm.h"
#include <esp_timer.h>
#include "b64.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <esp_system.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

static const char *MOOD_TAGS[15] = {
    "neutral","happy","sad","think","angry","sleepy","love","surprised","wink",
    "cool","dizzy","shy","excited","party","cyber"
};

static uint8_t mood_id_from_tag(const std::string &tag) {
    for (uint8_t i = 0; i < 15; i++) {
        if (tag == MOOD_TAGS[i]) return i;
    }
    return 0;
}

static uint8_t extract_reply_mood_and_text(const std::string &raw, std::string &out_text) {
    std::string t = raw;
    trim_str(t);
    uint8_t mid = 0;
    if (!t.empty() && t[0] == '[') {
        size_t e = t.find(']');
        if (e != std::string::npos && e > 1 && e < 14) {
            std::string tag = norm_text(t.substr(1, e - 1));
            mid = mood_id_from_tag(tag);
            t = t.substr(e + 1);
            trim_str(t);
        }
    }
    out_text = t;
    return mid;
}

static int vision_index_from_intent(local_intent_t in) {
    switch (in) {
        case INTENT_VISION_READ:   return VISION_READ;
        case INTENT_VISION_DEFECT: return VISION_DEFECT;
        case INTENT_VISION_COUNT:  return VISION_COUNT;
        default:                   return VISION_SEE;
    }
}

static const char *VISION_PROMPTS[4] = {
    [VISION_SEE]    = "Descrie ce se vede in imagine in romana, in 1-2 propozitii scurte. "
                      "Daca e o piesa electronica, rezistor sau cip, zi ce este si citeste inscriptiile. "
                      "Incepe cu [happy] [neutral] [think] sau [sad].",
    [VISION_READ]   = "Citeste exact textul din imagine si spune-l pe scurt. "
                      "Daca nu e niciun text, spune asta. "
                      "Incepe cu [happy] [neutral] [think] sau [sad].",
    [VISION_DEFECT] = "Analizeaza ca un tehnician: lipituri reci, componente lipsa, arsuri, condensatori umflati. "
                      "2 propozitii. Incepe cu [happy] [neutral] [think] sau [sad].",
    [VISION_COUNT]  = "Numara persoanele din imagine. Raspunde doar cu numarul si eventual genul. "
                      "Incepe cu [happy] [neutral] [think] sau [sad].",
};

const char *ai_vision_prompt(vision_mode_t mode) {
    int idx = (int)mode;
    if (idx < 0 || idx > 3) idx = 0;
    return VISION_PROMPTS[idx];
}

bool ai_dispatch_local(const char *msg, char *out_text, size_t out_cap, uint8_t *out_mood, bool *need_vision, vision_mode_t *vision_mode) {
    local_intent_reply_t lr = {};
    local_intent_t in = intent_classify(msg ? msg : "", &lr);
    if (in == INTENT_NONE) return false;

    if (in == INTENT_VISION_SEE || in == INTENT_VISION_READ ||
        in == INTENT_VISION_COUNT || in == INTENT_VISION_DEFECT) {
        overlay_push(OVL_LOW, 2000, lr.text ? lr.text : "Ma uit...", lr.mood);
        if (out_text && out_cap > 0) snprintf(out_text, out_cap, "%s", lr.text ? lr.text : "");
        if (out_mood) *out_mood = lr.mood;
        if (need_vision) *need_vision = true;
        if (vision_mode) *vision_mode = (vision_mode_t)vision_index_from_intent(in);
        return true;
    }

    char text_buf[192];
    if (in == INTENT_TEMP) {
        float soc = thermal_soc_celsius();
        if (std::isnan(soc)) {
            snprintf(text_buf, sizeof(text_buf), "Senzorul intern nu raspunde. Nu pot citi temperatura cipului.");
        } else {
            snprintf(text_buf, sizeof(text_buf),
                     "Temperatura interna a cipului e %.1f C (nu e vremea de afara), cam %lu ms/60s",
                     (double)soc, (unsigned long)thermal_cam_active_ms_recent());
        }
    } else if (in == INTENT_SHOW_IP) {
        char ipbuf[24] = {0};
        net_ip(ipbuf, sizeof(ipbuf));
        snprintf(text_buf, sizeof(text_buf), "IP: %s", ipbuf);
    } else if (in == INTENT_RESET_WIFI) {
        /* never erase on the spot: ask, and let main.cpp judge the answer */
        snprintf(text_buf, sizeof(text_buf), "%s", CONFIRM_ASK_TEXT);
    } else {
        snprintf(text_buf, sizeof(text_buf), "%s", lr.text ? lr.text : "");
    }

    overlay_prio_t prio = (in == INTENT_SHOW_IP || in == INTENT_RESET_WIFI) ? OVL_HIGH : OVL_LOW;
    /* the question has to stay on screen for as long as it can be answered */
    uint32_t ttl        = (in == INTENT_SHOW_IP) ? 5000
                        : (in == INTENT_RESET_WIFI) ? (CONFIRM_TIMEOUT_MS + 500) : 4000;
    overlay_push(prio, ttl, text_buf, lr.mood);

    bool state_handled = false;
    switch (in) {
        case INTENT_ATTENTION:  behavior_trigger_attention(0, 0); state_handled = true; break;
        case INTENT_PAUSE:      behavior_pause(lr.param ? lr.param : 30); state_handled = true; break;
        case INTENT_NIGHT:      behavior_pause(3600); state_handled = true; break;
        case INTENT_RESET_WIFI:
            /* Open the "Sigur? Spune da" window. The erase happens only in
               ai_erase_wifi_credentials(), called from main.cpp after a clear
               "da"; silence, a "nu" or any other sentence cancels it. */
            confirm_request(CONFIRM_KIND_WIFI_ERASE, esp_timer_get_time() / 1000);
            state_handled = true;
            break;
        default: break;
    }
    if (!state_handled) behavior_on_mood(lr.mood);

    if (out_text && out_cap > 0) snprintf(out_text, out_cap, "%s", text_buf);
    if (out_mood) *out_mood = lr.mood;
    if (need_vision) *need_vision = false;
    return true;
}

/* Performs the destructive action. Called only from the confirmation path in
   main.cpp, after a clear "da"; never from the intent classifier. */
void ai_erase_wifi_credentials(void) {
    /* Erase in one committed transaction before rebooting; without the commit a
       shared batch handle could be reset with the keys intact. */
    bool batched = config_begin_batch();
    config_erase_key("ssid");
    config_erase_key("pass");
    if (batched) config_commit_batch();
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
}

static const char *TAG = "ai";
/* bumped from the ask task, read from the UI loop / web server */
static std::atomic<int> cSTT{0}, cChat{0}, cVision{0}, cBackup{0};
void ai_stats(int *a, int *b, int *c, int *d) {
    if (a) *a = cSTT.load();
    if (b) *b = cChat.load();
    if (c) *c = cVision.load();
    if (d) *d = cBackup.load();
}
static std::atomic<int> cHttpPosts{0};
static std::atomic<int> s_groqRemainingDay{-1};
int ai_http_requests(void) { return cHttpPosts.load(); }
int ai_groq_remaining_day(void) { return s_groqRemainingDay.load(); }

static const char *GROQ_CHAT   = "https://api.groq.com/openai/v1/chat/completions";
static const char *GROQ_STT    = "https://api.groq.com/openai/v1/audio/transcriptions";
static const char *GROQ_MODELS = "https://api.groq.com/openai/v1/models";
static const char *GEM_CHAT    = "https://generativelanguage.googleapis.com/v1beta/openai/chat/completions";
static const char *GEM_MODELS   = "https://generativelanguage.googleapis.com/v1beta/models?pageSize=100";
// Active models: safe defaults here, replaced at boot by ai_autodetect() with what your keys can really use.
static char gGroqChat[64]   = "openai/gpt-oss-120b";
static char gGroqFast[64]   = "openai/gpt-oss-20b";
static char gGroqVision[96] = "qwen/qwen3.8-27b";
static char gGemMain[64]    = "gemini-3.8-flash";
static char gGemLite[64]    = "gemini-3.5-flash-lite";

/* ai_autodetect() rewrites these arrays while the ask worker / /api/models
   read them. Copy under a mutex so a request never sees a half-written id. */
static SemaphoreHandle_t s_modelMux = NULL;

struct ModelSnap {
  char chat[sizeof(gGroqChat)];
  char fast[sizeof(gGroqFast)];
  char vision[sizeof(gGroqVision)];
  char gemMain[sizeof(gGemMain)];
  char gemLite[sizeof(gGemLite)];
};

static void modelSnapshot(ModelSnap &m) {
  if (s_modelMux) xSemaphoreTake(s_modelMux, portMAX_DELAY);
  snprintf(m.chat, sizeof(m.chat), "%s", gGroqChat);
  snprintf(m.fast, sizeof(m.fast), "%s", gGroqFast);
  snprintf(m.vision, sizeof(m.vision), "%s", gGroqVision);
  snprintf(m.gemMain, sizeof(m.gemMain), "%s", gGemMain);
  snprintf(m.gemLite, sizeof(m.gemLite), "%s", gGemLite);
  if (s_modelMux) xSemaphoreGive(s_modelMux);
}

static void modelSet(char *dst, size_t cap, const char *src) {
  if (s_modelMux) xSemaphoreTake(s_modelMux, portMAX_DELAY);
  snprintf(dst, cap, "%s", src ? src : "");
  if (s_modelMux) xSemaphoreGive(s_modelMux);
}

static std::string gemUrl(const char *model) { return std::string("https://generativelanguage.googleapis.com/v1beta/models/") + model + ":generateContent"; }

static const char *SYS_PROMPT =
  "Esti un robot mic de birou, prietenos. Raspunde in romana, in maximum doua propozitii scurte, "
  "fara emoji si fara liste. Incepe raspunsul cu una din etichetele [happy] [neutral] [think] [sad].";

/* conversation history lives in PSRAM: it grows with every turn and must not
   fragment the internal heap that the TLS stack needs */
static std::vector<std::pair<mem::PsString, mem::PsString>, mem::PsramAllocator<std::pair<mem::PsString, mem::PsString>>> hist;

/* Response bodies can be tens of KB (model lists) and must not fragment the
   internal heap, so the collector is type-erased and the caller decides where
   the bytes land (std::string or a PSRAM-backed string). */
struct BodySink {
  virtual ~BodySink() = default;
  virtual void put(const char *d, size_t n) = 0;
};

template <typename S>
struct StringSink : BodySink {
  explicit StringSink(S &s) : s_(s) {}
  void put(const char *d, size_t n) override {
    /* Hard cap: never OOM on a rogue server. Once the cap is hit, latch it so a
       later small chunk (e.g. the closing '}') cannot be appended after a
       dropped middle one and hand back corrupt JSON. */
    if (truncated_ || s_.size() + n > 131072u) { truncated_ = true; return; }
    s_.append(d, n);
  }
  S &s_;
  bool truncated_ = false;
};

static esp_err_t onHttp(esp_http_client_event_t *e) {
  /* Groq reports the official daily quota left; Gemini does not send this header. */
  if (e->event_id == HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
      strcasecmp(e->header_key, "x-ratelimit-remaining-day") == 0) {
    int rem = atoi(e->header_value);
    if (rem >= 0 && rem <= 100000000) s_groqRemainingDay.store(rem);
  }
  if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data_len > 0) {
    static_cast<BodySink *>(e->user_data)->put((const char *)e->data, (size_t)e->data_len);
  }
  return ESP_OK;
}

template <typename S>
static int httpReq(esp_http_client_method_t method, const char *url, const char *ctype,
                   const char *auth, const char *googKey,
                   const uint8_t *body, size_t len, int timeoutMs, S &resp) {
  /* A lost Wi-Fi link must fail an API call immediately instead of waiting
     seconds for an SNTP sync that cannot happen. */
  if (!net_connected()) return -1;
  net_wait_time(5000);
  resp.clear();
  StringSink<S> sink(resp);
  esp_http_client_config_t cfgH = {};
  cfgH.url = url;
  cfgH.method = method;
  cfgH.timeout_ms = timeoutMs;
  cfgH.crt_bundle_attach = esp_crt_bundle_attach;
  cfgH.event_handler = onHttp;
  cfgH.user_data = &sink;
  cfgH.buffer_size = 4096;
  cfgH.buffer_size_tx = 2048;

  esp_http_client_handle_t cl = esp_http_client_init(&cfgH);
  if (!cl) return -1;
  esp_http_client_set_header(cl, "User-Agent", "deskbot/1");
  if (ctype)   esp_http_client_set_header(cl, "Content-Type", ctype);
  if (auth)    esp_http_client_set_header(cl, "Authorization", auth);
  if (googKey) esp_http_client_set_header(cl, "x-goog-api-key", googKey);
  if (method == HTTP_METHOD_POST && body && len > 0) {
    esp_http_client_set_post_field(cl, (const char *)body, (int)len);
  }

  esp_err_t e = esp_http_client_perform(cl);
  if (method == HTTP_METHOD_POST) cHttpPosts.fetch_add(1);   /* real request attempted, even on 4xx/5xx */
  int code = (e == ESP_OK) ? esp_http_client_get_status_code(cl) : -1;
  esp_http_client_cleanup(cl);
  return code;
}

template <typename S>
static int httpPost(const char *url, const char *ctype, const char *auth, const char *googKey,
                    const uint8_t *body, size_t len, S &resp) {
  return httpReq(HTTP_METHOD_POST, url, ctype, auth, googKey, body, len, 30000, resp);
}

template <typename S>
static int httpGet(const char *url, const char *auth, const char *googKey, S &resp) {
  return httpReq(HTTP_METHOD_GET, url, nullptr, auth, googKey, nullptr, 0, 8000, resp);
}

static std::string codeMsg(int code, const char *src) {
  if (code == -2) return "Memorie insuficienta";
  if (code == 429) return "Limita API atinsa";
  if (code == 401 || code == 403) return src ? (std::string("Cheie ") + src + " gresita") : "Cheie API gresita";
  if (code <= 0) return "Nu am internet";
  return src ? (std::string(src) + " API " + std::to_string(code)) : ("Eroare API " + std::to_string(code));
}

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void wavHeader(uint8_t *h, uint32_t dl) {
  memcpy(h, "RIFF", 4); put32(h + 4, 36 + dl); memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 16); put16(h + 20, 1); put16(h + 22, 1);
  put32(h + 24, RATE); put32(h + 28, RATE * 2);
  put16(h + 32, 2); put16(h + 34, 16);
  memcpy(h + 36, "data", 4); put32(h + 40, dl);
}

static bool sttGroq(const char *key, const int16_t *pcm, int n, std::string &text, int &code) {
  const std::string bnd = "----deskbot7e3a91";
  std::string head =
    "--" + bnd + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\nwhisper-large-v3-turbo\r\n"
    "--" + bnd + "\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\nro\r\n"
    "--" + bnd + "\r\nContent-Disposition: form-data; name=\"response_format\"\r\n\r\njson\r\n"
    "--" + bnd + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"a.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  std::string tail = "\r\n--" + bnd + "--\r\n";
  size_t dl = (size_t)n * 2, total = head.size() + 44 + dl + tail.size();
  uint8_t *buf = (uint8_t *)mem::alloc(total);
  if (!buf) { code = -2; return false; }

  memcpy(buf, head.data(), head.size());
  wavHeader(buf + head.size(), (uint32_t)dl);
  memcpy(buf + head.size() + 44, pcm, dl);
  memcpy(buf + head.size() + 44 + dl, tail.data(), tail.size());

  std::string auth = std::string("Bearer ") + key;
  std::string ctype = "multipart/form-data; boundary=" + bnd;
  mem::PsString resp;
  code = httpPost(GROQ_STT, ctype.c_str(), auth.c_str(), nullptr, buf, total, resp);
  mem::release(buf);
  if (code != 200) { ESP_LOGW(TAG, "Groq STT HTTP %d: %.120s", code, resp.c_str()); return false; }

  cJSON *j = cJSON_Parse(resp.c_str());
  if (!j) return false;
  cJSON *t = cJSON_GetObjectItem(j, "text");
  if (cJSON_IsString(t)) text = t->valuestring;
  cJSON_Delete(j);
  trim_str(text);
  /* An empty transcription (missing/"text":null) must let the caller fall back
     to the other provider instead of reporting a silent success. */
  return !text.empty();
}

static bool sttGemini(const char *url, const char *key, const int16_t *pcm, int n, std::string &text, int &code) {
  size_t dl = (size_t)n * 2, wlen = 44 + dl;
  uint8_t *wav = (uint8_t *)mem::alloc(wlen);
  if (!wav) { code = -2; return false; }
  wavHeader(wav, (uint32_t)dl);
  memcpy(wav + 44, pcm, dl);
  /* A 12 s clip is 384 KB of PCM -> 512 KB of base64. Keep both in PSRAM:
     an internal-DRAM string here aborts the firmware under -fno-exceptions.
     Check first, so exhaustion degrades to "Memorie insuficienta" (code -2). */
  if (!mem::can_alloc(b64::encoded_len(wlen) * 2 + 8192)) { mem::release(wav); code = -2; return false; }
  mem::PsString b64 = b64::encode<mem::PsString>(wav, wlen);
  mem::release(wav);

  cJSON *root = cJSON_CreateObject();
  if (!root) { code = -2; return false; }
  cJSON *cands = cJSON_AddArrayToObject(root, "contents");
  cJSON *item = cJSON_CreateObject();
  if (!cands || !item) { cJSON_Delete(item); cJSON_Delete(root); code = -2; return false; }
  cJSON *parts = cJSON_AddArrayToObject(item, "parts");
  cJSON *p1 = cJSON_CreateObject();
  cJSON *p2 = cJSON_CreateObject();
  cJSON *inl = p2 ? cJSON_AddObjectToObject(p2, "inline_data") : nullptr;
  cJSON *gcfg = cJSON_AddObjectToObject(root, "generationConfig");
  if (!parts || !p1 || !p2 || !inl || !gcfg) {
    cJSON_Delete(p1);
    cJSON_Delete(p2);
    cJSON_Delete(item);
    cJSON_Delete(root);
    code = -2;
    return false;
  }
  cJSON_AddStringToObject(p1, "text", "Transcrie exact ce se spune in romana sau engleza. Raspunde DOAR cu textul, fara comentarii.");
  cJSON_AddItemToArray(parts, p1);
  cJSON_AddStringToObject(inl, "mime_type", "audio/wav");
  cJSON_AddStringToObject(inl, "data", b64.c_str());
  cJSON_AddItemToArray(parts, p2);
  cJSON_AddItemToArray(cands, item);
  cJSON_AddNumberToObject(gcfg, "maxOutputTokens", 512);
  /* thinkingLevel exists only from Gemini 3 on (2.x answers HTTP 400); Gemini 3
     in turn has deprecated the sampling parameters, so send one or the other. */
  if (strstr(url, "/gemini-2")) {
    cJSON_AddNumberToObject(gcfg, "temperature", 0);
  } else {
    cJSON *tc = cJSON_AddObjectToObject(gcfg, "thinkingConfig");
    if (!tc) { cJSON_Delete(root); code = -2; return false; }
    cJSON_AddStringToObject(tc, "thinkingLevel", "LOW");
  }

  char *body = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (!body) { code = -2; return false; }
  mem::PsString resp;
  code = httpPost(url, "application/json", nullptr, key, (const uint8_t *)body, strlen(body), resp);
  cJSON_free(body);
  if (code != 200) { ESP_LOGW(TAG, "Gemini STT HTTP %d: %.180s", code, resp.c_str()); return false; }

  cJSON *j = cJSON_Parse(resp.c_str());
  if (j) {
    cJSON *ca = cJSON_GetObjectItem(j, "candidates");
    cJSON *c0 = cJSON_GetArrayItem(ca, 0);
    cJSON *co = cJSON_GetObjectItem(c0, "content");
    cJSON *pa = cJSON_GetObjectItem(co, "parts");
    cJSON *pt = cJSON_GetArrayItem(pa, 0);
    cJSON *tx = cJSON_GetObjectItem(pt, "text");
    if (cJSON_IsString(tx)) text = tx->valuestring;
    cJSON_Delete(j);
  }
  trim_str(text);
  /* Empty/safety-blocked response: fall back to Groq instead of "succeeding". */
  return !text.empty();
}

bool ai_stt(const deskbot_cfg_t *c, const int16_t *pcm, int n, std::string &text, std::string &err) {
  text.clear();
  if (!c) { err = "Config lipsa"; return false; }
  if (!pcm || n <= 0) { err = "Audio invalid"; return false; }
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  ModelSnap m;
  modelSnapshot(m);
  int code = 0;
  const char *src = nullptr;
  // Whisper is weak at Romanian: Gemini transcribes it much better, so it goes first whenever a Gemini key exists (Groq = backup).
  bool preferGem = c->gemini_key[0] != 0 || !c->groq_key[0];
  if (!preferGem) {
    cSTT.fetch_add(1);
    src = "Groq";
    if (sttGroq(c->groq_key, pcm, n, text, code)) return true;
    if (c->gemini_key[0]) {
      cBackup.fetch_add(1);
      src = "Gemini";
      if (sttGemini(gemUrl(m.gemMain).c_str(), c->gemini_key, pcm, n, text, code)) return true;
      if (sttGemini(gemUrl(m.gemLite).c_str(), c->gemini_key, pcm, n, text, code)) return true;
    }
  } else {
    cSTT.fetch_add(1);
    src = "Gemini";
    if (sttGemini(gemUrl(m.gemMain).c_str(), c->gemini_key, pcm, n, text, code)) return true;
    if (sttGemini(gemUrl(m.gemLite).c_str(), c->gemini_key, pcm, n, text, code)) return true;
    if (c->groq_key[0]) {
      cBackup.fetch_add(1);
      src = "Groq";
      if (sttGroq(c->groq_key, pcm, n, text, code)) return true;
    }
  }
  err = codeMsg(code, src);
  return false;
}

static void stripThinkTags(std::string &s) {
  for (;;) {
    size_t a = s.find("<think>");
    if (a == std::string::npos) break;
    size_t b = s.find("</think>", a);
    if (b == std::string::npos) { s.erase(a); break; }
    s.erase(a, b + 8 - a);
  }
}

static bool supportsReasoningParam(const char *model) {
  if (!model) return false;
  return strstr(model, "gpt-oss") != nullptr ||
         strstr(model, "qwen") != nullptr ||
         strstr(model, "deepseek") != nullptr;
}

static bool looksLikeGeminiModel(const char *model) {
  if (!model) return false;
  return strncmp(model, "gemini", 6) == 0 || strncmp(model, "gemma", 5) == 0;
}

static std::string cleanModelId(const char *raw) {
  if (!raw) return "";
  std::string s(raw);
  trim_str(s);
  if (s.rfind("models/", 0) == 0) s = s.substr(7);
  if (s == "auto") return "";
  /* model ids go into a URL path: keep only the characters real ids use */
  std::string o;
  for (char ch : s) {
    unsigned char u = (unsigned char)ch;
    if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') ||
        ch == '-' || ch == '_' || ch == '.' || ch == ':' || ch == '/') o.push_back(ch);
  }
  if (o.empty()) return "";
  return o;
}

static bool openaiChatAttempt(const char *url, const char *key, const char *model,
                              cJSON *msgs, std::string &reply, int &code, bool isGroq, bool useReasoning) {
  reply.clear();   /* a stale reply must never make an empty/null 200 body look like success */
  cJSON *req = cJSON_CreateObject();
  if (!req) { code = -2; return false; }
  cJSON_AddStringToObject(req, "model", model);
  cJSON_AddNumberToObject(req, "max_tokens", 768);
  cJSON_AddNumberToObject(req, "temperature", 0.6);
  if (useReasoning) {
    cJSON_AddStringToObject(req, "reasoning_effort", "low");
    if (isGroq) cJSON_AddStringToObject(req, "reasoning_format", "parsed");
  }
  cJSON_AddItemToObject(req, "messages", cJSON_Duplicate(msgs, 1));
  char *body = cJSON_PrintUnformatted(req);
  cJSON_Delete(req);
  if (!body) { code = -2; return false; }

  std::string auth = std::string("Bearer ") + key;
  mem::PsString resp;
  code = httpPost(url, "application/json", auth.c_str(), nullptr, (const uint8_t *)body, strlen(body), resp);
  cJSON_free(body);
  if (code != 200) {
    ESP_LOGW(TAG, "%s (%s) HTTP %d: %.180s", isGroq ? "Groq" : "Gemini", model, code, resp.c_str());
    return false;
  }

  cJSON *j = cJSON_Parse(resp.c_str());
  if (!j) return false;
  cJSON *ch = cJSON_GetArrayItem(cJSON_GetObjectItem(j, "choices"), 0);
  cJSON *ms = cJSON_GetObjectItem(ch, "message");
  cJSON *ct = cJSON_GetObjectItem(ms, "content");
  if (cJSON_IsString(ct)) reply = ct->valuestring;
  cJSON_Delete(j);
  stripThinkTags(reply);
  trim_str(reply);
  return !reply.empty();
}

static bool openaiChat(const char *url, const char *key, const char *model,
                       cJSON *msgs, std::string &reply, int &code, bool isGroq) {
  bool reason = supportsReasoningParam(model);
  if (openaiChatAttempt(url, key, model, msgs, reply, code, isGroq, reason)) return true;
  if (reason && code == 400) {
    ESP_LOGI(TAG, "Retry %s fara reasoning params", model);
    return openaiChatAttempt(url, key, model, msgs, reply, code, isGroq, false);
  }
  return false;
}

static bool runDefaultChain(const deskbot_cfg_t *c, cJSON *msgs, std::string &reply, int &code,
                            const char *&src, bool vision, const char *preferProv) {
  ModelSnap m;
  modelSnapshot(m);
  bool tryGroqFirst = (strcmp(preferProv, "gemini") != 0) && c->groq_key[0];
  bool onlyProv = (strcmp(preferProv, "groq") == 0 || strcmp(preferProv, "gemini") == 0);
  if (tryGroqFirst) {
    src = "Groq";
    bool ok = openaiChat(GROQ_CHAT, c->groq_key, vision ? m.vision : m.chat, msgs, reply, code, true);
    if (!ok && !vision) ok = openaiChat(GROQ_CHAT, c->groq_key, m.fast, msgs, reply, code, true);
    if (!ok && !onlyProv && c->gemini_key[0]) {
      cBackup.fetch_add(1);
      src = "Gemini";
      ok = openaiChat(GEM_CHAT, c->gemini_key, m.gemMain, msgs, reply, code, false);
      if (!ok) ok = openaiChat(GEM_CHAT, c->gemini_key, m.gemLite, msgs, reply, code, false);
    }
    return ok;
  }
  if (c->gemini_key[0]) {
    src = "Gemini";
    bool ok = openaiChat(GEM_CHAT, c->gemini_key, m.gemMain, msgs, reply, code, false);
    if (!ok) ok = openaiChat(GEM_CHAT, c->gemini_key, m.gemLite, msgs, reply, code, false);
    if (!ok && !onlyProv && c->groq_key[0]) {
      cBackup.fetch_add(1);
      src = "Groq";
      ok = openaiChat(GROQ_CHAT, c->groq_key, vision ? m.vision : m.chat, msgs, reply, code, true);
      if (!ok && !vision) ok = openaiChat(GROQ_CHAT, c->groq_key, m.fast, msgs, reply, code, true);
    }
    return ok;
  }
  return false;
}

bool ai_chat(const deskbot_cfg_t *c, const std::string &user, std::string &reply, std::string &err) {
  if (!c) { err = "Config lipsa"; return false; }
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  cJSON *msgs = cJSON_CreateArray();
  if (!msgs) { err = "Memorie insuficienta"; return false; }
  auto addMsg = [&](const char *role, const char *txt) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return;
    cJSON_AddStringToObject(o, "role", role);
    cJSON_AddStringToObject(o, "content", txt);
    cJSON_AddItemToArray(msgs, o);
  };
  addMsg("system", SYS_PROMPT);
  for (size_t i = 0; i < hist.size(); i++) addMsg(hist[i].first.c_str(), hist[i].second.c_str());
  addMsg("user", user.c_str());

  int code = 0;
  const char *src = nullptr;
  bool ok = false;
  cChat.fetch_add(1);
  const char *prov = c->ai_provider[0] ? c->ai_provider : "auto";
  std::string chosen = cleanModelId(c->ai_model);

  if (!chosen.empty()) {
    bool useGem = (strcmp(prov, "gemini") == 0) || (strcmp(prov, "auto") == 0 && looksLikeGeminiModel(chosen.c_str()));
    if (useGem && !c->gemini_key[0] && strcmp(prov, "auto") == 0 && c->groq_key[0]) useGem = false;
    if (!useGem && !c->groq_key[0] && strcmp(prov, "auto") == 0 && c->gemini_key[0]) useGem = true;
    src = useGem ? "Gemini" : "Groq";
    const char *key = useGem ? c->gemini_key : c->groq_key;
    if (key[0]) {
      ESP_LOGI(TAG, "Chat model: %s (%s)", chosen.c_str(), src);
      ok = openaiChat(useGem ? GEM_CHAT : GROQ_CHAT, key, chosen.c_str(), msgs, reply, code, !useGem);
    } else {
      code = 401;
    }
    /* 400/404 = the saved model was retired or is not offered to this key: use the
       default one (same provider when one is forced) instead of failing forever. */
    if (!ok && (strcmp(prov, "auto") == 0 || code == 400 || code == 404)) {
      cBackup.fetch_add(1);
      ok = runDefaultChain(c, msgs, reply, code, src, false, prov);
    }
  } else {
    if (strcmp(prov, "groq") == 0 && !c->groq_key[0]) { code = 401; src = "Groq"; }
    else if (strcmp(prov, "gemini") == 0 && !c->gemini_key[0]) { code = 401; src = "Gemini"; }
    else ok = runDefaultChain(c, msgs, reply, code, src, false, prov);
  }

  cJSON_Delete(msgs);
  if (!ok) { err = codeMsg(code, src); return false; }

  hist.push_back(std::make_pair(mem::PsString("user"), mem::PsString(user.c_str())));
  hist.push_back(std::make_pair(mem::PsString("assistant"), mem::PsString(reply.c_str())));
  if (hist.size() > 6) hist.erase(hist.begin(), hist.begin() + 2);
  {
    std::string parsed_text;
    uint8_t parsed_mood = extract_reply_mood_and_text(reply, parsed_text);
    overlay_clear_low();
    overlay_push(OVL_LOW, 4000, parsed_text.c_str(), parsed_mood);
    behavior_on_mood(parsed_mood);
  }
  return true;
}

bool ai_vision(const deskbot_cfg_t *c, const uint8_t *jpg, size_t len, const std::string &question, std::string &reply, std::string &err) {
  if (!c) { err = "Config lipsa"; return false; }
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  if (!jpg || len == 0) { err = "Poza invalida"; return false; }
  /* The JPEG is already in PSRAM (cam_photo), so its base64 copy must live
     there too: an SVGA frame is ~100 KB -> ~133 KB of text. Check first so an
     exhausted pool returns "Memorie insuficienta" instead of aborting. */
  if (!mem::can_alloc(b64::encoded_len(len) * 2 + 8192)) { err = "Memorie insuficienta"; return false; }
  mem::PsString dataUrl("data:image/jpeg;base64,");
  {
    mem::PsString b64 = b64::encode<mem::PsString>(jpg, len);
    dataUrl += b64;
  }

  cJSON *msgs = cJSON_CreateArray();
  if (!msgs) { err = "Memorie insuficienta"; return false; }
  cJSON *u = cJSON_CreateObject();
  cJSON_AddStringToObject(u, "role", "user");
  cJSON *content = cJSON_AddArrayToObject(u, "content");
  cJSON *p1 = cJSON_CreateObject();
  cJSON_AddStringToObject(p1, "type", "text");
  /* The built-in VISION_PROMPTS already end with the mood hint; only add it for
     a caller-supplied question, so VISION_COUNT is not contradicted. */
  std::string q = question;
  if (q.find("[happy]") == std::string::npos)
    q += " Raspunde in romana in 1-2 propozitii scurte si incepe cu [happy] [neutral] [think] sau [sad].";
  cJSON_AddStringToObject(p1, "text", q.c_str());
  cJSON_AddItemToArray(content, p1);
  cJSON *p2 = cJSON_CreateObject();
  cJSON_AddStringToObject(p2, "type", "image_url");
  cJSON *iu = cJSON_AddObjectToObject(p2, "image_url");
  cJSON_AddStringToObject(iu, "url", dataUrl.c_str());
  mem::PsString().swap(dataUrl);   /* cJSON already holds its own copy of the JPEG */
  cJSON_AddItemToArray(content, p2);
  cJSON_AddItemToArray(msgs, u);

  int code = 0;
  const char *src = nullptr;
  bool ok = false;
  cVision.fetch_add(1);
  const char *prov = c->ai_provider[0] ? c->ai_provider : "auto";
  std::string chosen = cleanModelId(c->vis_model);

  if (!chosen.empty()) {
    bool useGem = (strcmp(prov, "gemini") == 0) || (strcmp(prov, "auto") == 0 && looksLikeGeminiModel(chosen.c_str()));
    if (useGem && !c->gemini_key[0] && strcmp(prov, "auto") == 0 && c->groq_key[0]) useGem = false;
    if (!useGem && !c->groq_key[0] && strcmp(prov, "auto") == 0 && c->gemini_key[0]) useGem = true;
    src = useGem ? "Gemini" : "Groq";
    const char *key = useGem ? c->gemini_key : c->groq_key;
    if (key[0]) {
      ESP_LOGI(TAG, "Vision model: %s (%s)", chosen.c_str(), src);
      ok = openaiChat(useGem ? GEM_CHAT : GROQ_CHAT, key, chosen.c_str(), msgs, reply, code, !useGem);
    } else {
      code = 401;
    }
    /* 400/404 = the saved model was retired or is not offered to this key: use the
       default one (same provider when one is forced) instead of failing forever. */
    if (!ok && (strcmp(prov, "auto") == 0 || code == 400 || code == 404)) {
      cBackup.fetch_add(1);
      ok = runDefaultChain(c, msgs, reply, code, src, true, prov);
    }
  } else {
    if (strcmp(prov, "groq") == 0 && !c->groq_key[0]) { code = 401; src = "Groq"; }
    else if (strcmp(prov, "gemini") == 0 && !c->gemini_key[0]) { code = 401; src = "Gemini"; }
    else ok = runDefaultChain(c, msgs, reply, code, src, true, prov);
  }

  cJSON_Delete(msgs);
  if (!ok) { err = codeMsg(code, src); return false; }
  {
    std::string parsed_text;
    uint8_t parsed_mood = extract_reply_mood_and_text(reply, parsed_text);
    overlay_clear_low();
    overlay_push(OVL_LOW, 4000, parsed_text.c_str(), parsed_mood);
    behavior_on_mood(parsed_mood);
  }
  return true;
}

static bool hasPrefix(const char *s, const char *p) { return s && strncmp(s, p, strlen(p)) == 0; }

template <class Vec>
static void addUnique(Vec &v, const char *id) {
  if (!id || !id[0] || strlen(id) >= 64) return;
  for (const auto &x : v) {
    if (x == id) return;
  }
  v.emplace_back(id);
}

/* /api/models builds this JSON, but the fetch behind it is blocking TLS that
   must never run inside the single-threaded HTTP server task (it would freeze
   /api/status). The boot model task computes it once and caches it here. */
static mem::PsString s_modelsCache;
static SemaphoreHandle_t s_modelsCacheMux = NULL;

static void aiModelsCacheStore(const mem::PsString &j) {
  if (s_modelsCacheMux && xSemaphoreTake(s_modelsCacheMux, portMAX_DELAY) == pdTRUE) {
    s_modelsCache = j;
    xSemaphoreGive(s_modelsCacheMux);
  }
}

void ai_mem_init(void) {
  if (!s_modelMux) s_modelMux = xSemaphoreCreateMutex();
  if (!s_modelsCacheMux) s_modelsCacheMux = xSemaphoreCreateMutex();
  mem::cjson_use_psram();   /* every JSON tree we parse or print is transient + big */
}

static bool composeModelsJson(const deskbot_cfg_t *c, bool fetchedGroq, bool fetchedGem,
                              std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> &groqList,
                              std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> &gemList,
                              const std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> &groqLive,
                              const std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> &gemLive,
                              mem::PsString &jsonOut) {
  std::sort(groqList.begin(), groqList.end());
  std::sort(gemList.begin(), gemList.end());

  cJSON *root = cJSON_CreateObject();
  if (!root) return false;
  cJSON_AddBoolToObject(root, "ok", true);
  cJSON_AddBoolToObject(root, "has_groq", c->groq_key[0] != '\0');
  cJSON_AddBoolToObject(root, "has_gemini", c->gemini_key[0] != '\0');
  cJSON_AddBoolToObject(root, "fetched_groq", fetchedGroq);
  cJSON_AddBoolToObject(root, "fetched_gemini", fetchedGem);
  cJSON_AddStringToObject(root, "provider", c->ai_provider[0] ? c->ai_provider : "auto");
  cJSON_AddStringToObject(root, "model", c->ai_model);
  cJSON_AddStringToObject(root, "vis_model", c->vis_model);

  cJSON *ga = cJSON_AddArrayToObject(root, "groq");
  for (const auto &mm : groqList) cJSON_AddItemToArray(ga, cJSON_CreateString(mm.c_str()));
  cJSON *ma = cJSON_AddArrayToObject(root, "gemini");
  for (const auto &mm : gemList) cJSON_AddItemToArray(ma, cJSON_CreateString(mm.c_str()));
  cJSON *gl = cJSON_AddArrayToObject(root, "groq_live");
  for (const auto &mm : groqLive) cJSON_AddItemToArray(gl, cJSON_CreateString(mm.c_str()));
  cJSON *ml = cJSON_AddArrayToObject(root, "gemini_live");
  for (const auto &mm : gemLive) cJSON_AddItemToArray(ml, cJSON_CreateString(mm.c_str()));

  char *raw = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (!raw) return false;
  jsonOut = raw;
  cJSON_free(raw);
  return true;
}

/* The cached lists are from boot, but the choice and the keys may have been
   saved since: overwrite those fields with the live config. */
static bool refreshModelsCfg(const deskbot_cfg_t *c, mem::PsString &json) {
  cJSON *root = cJSON_Parse(json.c_str());
  if (!root) return false;
  cJSON_ReplaceItemInObject(root, "has_groq", cJSON_CreateBool(c->groq_key[0] != '\0'));
  cJSON_ReplaceItemInObject(root, "has_gemini", cJSON_CreateBool(c->gemini_key[0] != '\0'));
  cJSON_ReplaceItemInObject(root, "provider", cJSON_CreateString(c->ai_provider[0] ? c->ai_provider : "auto"));
  cJSON_ReplaceItemInObject(root, "model", cJSON_CreateString(c->ai_model));
  cJSON_ReplaceItemInObject(root, "vis_model", cJSON_CreateString(c->vis_model));
  char *raw = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (!raw) return false;
  json = raw;
  cJSON_free(raw);
  return true;
}

bool ai_models_cached(const deskbot_cfg_t *c, mem::PsString &jsonOut) {
  if (!c) return false;
  if (s_modelsCacheMux && xSemaphoreTake(s_modelsCacheMux, portMAX_DELAY) == pdTRUE) {
    bool have = !s_modelsCache.empty();
    if (have) jsonOut = s_modelsCache;
    xSemaphoreGive(s_modelsCacheMux);
    if (have && refreshModelsCfg(c, jsonOut)) return true;
  }
  /* Not detected yet: answer instantly from the built-in defaults instead of
     running blocking TLS inside the HTTP server task. */
  ModelSnap m;
  modelSnapshot(m);
  std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> groqList, gemList, groqLive, gemLive;
  addUnique(groqList, m.chat); addUnique(groqList, m.fast); addUnique(groqList, m.vision);
  addUnique(gemList, m.gemMain); addUnique(gemList, m.gemLite); addUnique(gemList, "gemini-3.8-flash");
  return composeModelsJson(c, false, false, groqList, gemList, groqLive, gemLive, jsonOut);
}

bool ai_list_models(const deskbot_cfg_t *c, mem::PsString &jsonOut) {
  if (!c) return false;
  ModelSnap m;
  modelSnapshot(m);
  using ModelVec = std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>>;
  ModelVec groqList;   /* live models + defaults, for the UI */
  ModelVec gemList;
  ModelVec groqLive;   /* strictly what the API reported */
  ModelVec gemLive;
  bool fetchedGroq = false, fetchedGem = false;

  if (c->groq_key[0]) {
    mem::PsString resp;
    std::string auth = std::string("Bearer ") + c->groq_key;
    int code = httpGet(GROQ_MODELS, auth.c_str(), nullptr, resp);
    if (code == 200 && !resp.empty()) {
      cJSON *j = cJSON_Parse(resp.c_str());
      resp.clear();
      if (j) {
        cJSON *arr = cJSON_GetObjectItem(j, "data");
        int n = cJSON_GetArraySize(arr);
        for (int i = 0; i < n && groqList.size() < 64; i++) {
          cJSON *it = cJSON_GetArrayItem(arr, i);
          cJSON *id = cJSON_GetObjectItem(it, "id");
          if (!cJSON_IsString(id) || !id->valuestring[0]) continue;
          const char *s = id->valuestring;
          if (hasPrefix(s, "whisper") || strstr(s, "-tts") || strstr(s, "orpheus") || strstr(s, "playai")) continue;
          addUnique(groqList, s);
        }
        cJSON_Delete(j);
        fetchedGroq = !groqList.empty();
        groqLive = groqList;
      }
    } else {
      ESP_LOGW(TAG, "Groq /models HTTP %d", code);
    }
  }
  addUnique(groqList, m.chat);
  addUnique(groqList, m.fast);
  addUnique(groqList, m.vision);

  if (c->gemini_key[0]) {
    mem::PsString resp;
    int code = httpGet(GEM_MODELS, nullptr, c->gemini_key, resp);
    if (code == 200 && !resp.empty()) {
      cJSON *j = cJSON_Parse(resp.c_str());
      resp.clear();
      if (j) {
        cJSON *arr = cJSON_GetObjectItem(j, "models");
        int n = cJSON_GetArraySize(arr);
        for (int i = 0; i < n && gemList.size() < 64; i++) {
          cJSON *it = cJSON_GetArrayItem(arr, i);
          cJSON *nm = cJSON_GetObjectItem(it, "name");
          if (!cJSON_IsString(nm) || !nm->valuestring[0]) continue;
          std::string id = cleanModelId(nm->valuestring);
          if (id.empty()) continue;
          if (id.find("embedding") != std::string::npos || id.find("imagen") != std::string::npos ||
              id.find("veo") != std::string::npos || id.find("tts") != std::string::npos ||
              id.find("aqa") != std::string::npos || id.find("robotics") != std::string::npos) continue;
          cJSON *meth = cJSON_GetObjectItem(it, "supportedGenerationMethods");
          bool canGen = !cJSON_IsArray(meth);
          if (cJSON_IsArray(meth)) {
            int mn = cJSON_GetArraySize(meth);
            for (int k = 0; k < mn; k++) {
              cJSON *m = cJSON_GetArrayItem(meth, k);
              if (cJSON_IsString(m) && strcmp(m->valuestring, "generateContent") == 0) { canGen = true; break; }
            }
          }
          if (canGen) addUnique(gemList, id.c_str());
        }
        cJSON_Delete(j);
        fetchedGem = !gemList.empty();
        gemLive = gemList;
      }
    } else {
      ESP_LOGW(TAG, "Gemini /models HTTP %d", code);
    }
  }
  addUnique(gemList, m.gemMain);
  addUnique(gemList, m.gemLite);
  addUnique(gemList, "gemini-3.8-flash");

  bool ok = composeModelsJson(c, fetchedGroq, fetchedGem, groqList, gemList, groqLive, gemLive, jsonOut);
  if (ok) aiModelsCacheStore(jsonOut);
  return ok;
}

// ---- boot: read the keys, ask both APIs which models they offer, pick the best free-tier-friendly ones ----
template <class Vec>
static bool inList(const Vec &v, const char *id) { for (const auto &x : v) if (x == id) return true; return false; }

// highest "gemini-<ver><suffix>"; preferExact wins, a stable model beats "-preview-*"/"-exp"
/* Gemini ids are "gemini-<major>.<minor>...". strtof() reads "3.10" as 3.1 and
   would rank it BELOW 3.8; compare the dotted components numerically instead. */
static bool gemVerGreater(const char *a, const char *b) {
  for (;;) {
    if (*a == '.') a++;
    if (*b == '.') b++;
    if (*a < '0' || *a > '9' || *b < '0' || *b > '9') return false;
    char *ea = nullptr, *eb = nullptr;
    long va = strtol(a, &ea, 10), vb = strtol(b, &eb, 10);
    if (va != vb) return va > vb;
    a = ea; b = eb;
    if (*a != '.' && *b != '.') return false;   /* both versions ended: equal */
  }
}

static mem::PsString bestGeminiFlash(const std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>> &v, const char *suffix, const char *preferExact) {
  if (preferExact && inList(v, preferExact)) return mem::PsString(preferExact);
  mem::PsString bestStable, bestPreview;
  for (const auto &id : v) {
    if (id.compare(0, 7, "gemini-") != 0) continue;
    char *end = nullptr;
    strtof(id.c_str() + 7, &end);   /* only to locate where the version ends */
    if (end == id.c_str() + 7) continue;
    size_t slen = strlen(suffix);
    if (strncmp(end, suffix, slen) != 0) continue;
    const char *rest = end + slen;
    if (*rest == '\0') {
      if (bestStable.empty() || gemVerGreater(id.c_str() + 7, bestStable.c_str() + 7)) bestStable = id;
    } else if (strncmp(rest, "-preview", 8) == 0 || strncmp(rest, "-exp", 4) == 0) {
      /* Only real preview/experimental tags may compete as a fallback:
         "gemini-3.5-flash-lite" must never be picked as the *main* Flash. */
      if (bestPreview.empty() || gemVerGreater(id.c_str() + 7, bestPreview.c_str() + 7)) bestPreview = id;
    }
  }
  return !bestStable.empty() ? bestStable : bestPreview;
}

void ai_autodetect(const deskbot_cfg_t *c) {
  if (!c) return;
  if (!c->groq_key[0] && !c->gemini_key[0]) return;
  mem::PsString js;
  if (!ai_list_models(c, js)) { ESP_LOGW(TAG, "autodetect: nu pot lista modelele"); return; }
  cJSON *r = cJSON_Parse(js.c_str());
  js.clear();
  if (!r) return;

  using ModelVec = std::vector<mem::PsString, mem::PsramAllocator<mem::PsString>>;
  auto vec = [&](const char *key) {
    ModelVec v;
    cJSON *a = cJSON_GetObjectItem(r, key);
    for (int i = 0, n = cJSON_GetArraySize(a); i < n; i++) {
      cJSON *it = cJSON_GetArrayItem(a, i);
      if (cJSON_IsString(it)) v.push_back(it->valuestring);
    }
    return v;
  };
  ModelVec groqLive = vec("groq_live"), gemLive = vec("gemini_live");
  bool fg = cJSON_IsTrue(cJSON_GetObjectItem(r, "fetched_groq"));
  bool fm = cJSON_IsTrue(cJSON_GetObjectItem(r, "fetched_gemini"));
  cJSON_Delete(r);
  if (!fg) groqLive.clear();   /* defaults only, never a stale compile-time name mixed with a live list */
  if (!fm) gemLive.clear();

  if (fg && !groqLive.empty()) {
    static const char *chatPref[] = {"openai/gpt-oss-120b", "llama-3.3-70b-versatile",
                                     "openai/gpt-oss-20b", "llama-3.1-8b-instant"};
    mem::PsString chat, fast;
    for (const char *p : chatPref) {
      if (!inList(groqLive, p)) continue;
      if (chat.empty()) chat = p;
      else if (fast.empty()) { fast = p; break; }
    }
    if (chat.empty()) {   /* unknown future lineup: first plain text model reported */
      for (const auto &id : groqLive) {
        if (id.find("whisper") != std::string::npos || id.find("-tts") != std::string::npos ||
            id.find("vision") != std::string::npos || id.find("llama-4") != std::string::npos) continue;
        chat = id; break;
      }
    }
    if (!chat.empty()) modelSet(gGroqChat, sizeof gGroqChat, chat.c_str());
    if (!fast.empty()) modelSet(gGroqFast, sizeof gGroqFast, fast.c_str());
    else if (!chat.empty()) modelSet(gGroqFast, sizeof gGroqFast, chat.c_str());

    /* Groq retires vision models often: scan the live list instead of a fixed name */
    static const char *visPref[] = {"qwen3.8", "qwen3.6", "qwen3-vl", "qwen2.5-vl",
                                    "gemma-3", "pixtral", "llava", "-vl", "vision"};
    mem::PsString vis;
    for (const char *p : visPref) {
      for (const auto &id : groqLive) if (id.find(p) != std::string::npos) { vis = id; break; }
      if (!vis.empty()) break;
    }
    if (!vis.empty()) modelSet(gGroqVision, sizeof gGroqVision, vis.c_str());
    else { ModelSnap s0; modelSnapshot(s0); ESP_LOGW(TAG, "Niciun model Vision in lista Groq; ramane %s", s0.vision); }
  }

  if (fm && !gemLive.empty()) {
    mem::PsString mainM = bestGeminiFlash(gemLive, "-flash", "gemini-3.8-flash");
    mem::PsString lite  = bestGeminiFlash(gemLive, "-flash-lite", "gemini-3.5-flash-lite");
    ModelSnap s0; modelSnapshot(s0);   /* current ids, read under the mutex */
    if (!mainM.empty()) modelSet(gGemMain, sizeof gGemMain, mainM.c_str());
    else ESP_LOGW(TAG, "Niciun model Gemini Flash in lista; ramane %s", s0.gemMain);
    /* lite falls back to the (possibly just-updated) main flash */
    const char *flash = mainM.empty() ? s0.gemMain : mainM.c_str();
    if (!lite.empty()) modelSet(gGemLite, sizeof gGemLite, lite.c_str());
    else modelSet(gGemLite, sizeof gGemLite, flash);
  }

  ModelSnap snap;
  modelSnapshot(snap);
  ESP_LOGI(TAG, "Modele active: groq chat=%s fast=%s vision=%s | gemini=%s lite=%s (liste live: groq=%d gemini=%d)",
           snap.chat, snap.fast, snap.vision, snap.gemMain, snap.gemLite, fg ? 1 : 0, fm ? 1 : 0);
}
