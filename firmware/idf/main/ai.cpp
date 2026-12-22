#include "ai.h"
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
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <esp_system.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <algorithm>
#include <vector>

typedef enum { LOCAL_NOT_FOUND = 0, LOCAL_HANDLED, LOCAL_NEED_VISION } local_result_t;

typedef enum {
    ACT_NONE = 0, ACT_BLINK, ACT_ATTENTION, ACT_PAUSE, ACT_NIGHT,
    ACT_RESET_WIFI, ACT_SHOW_IP, ACT_TEMP, ACT_VISION,
} local_action_t;

typedef struct {
    const char *text;
    uint8_t     mood;
    local_action_t action;
    uint32_t    param;
} local_reply_t;

static local_result_t try_local_command(const char *msg, local_reply_t *out) {
    std::string n = norm_text(msg ? msg : "");   // lowercase words without diacritics
    const int words = word_count(n);

    if (has_phrase(n, "ce vezi")) {
        out->text = "Ma uit..."; out->mood = 3;
        out->action = ACT_VISION; out->param = VISION_SEE;
        return LOCAL_NEED_VISION;
    }
    if (has_phrase(n, "citeste asta")) {
        out->text = "Citesc..."; out->mood = 3;
        out->action = ACT_VISION; out->param = VISION_READ;
        return LOCAL_NEED_VISION;
    }
    if (has_word_prefix(n, "numara persoane")) {
        out->text = "Numar..."; out->mood = 3;
        out->action = ACT_VISION; out->param = VISION_COUNT;
        return LOCAL_NEED_VISION;
    }
    if (has_phrase(n, "verifica piesa")) {
        out->text = "Verific..."; out->mood = 3;
        out->action = ACT_VISION; out->param = VISION_DEFECT;
        return LOCAL_NEED_VISION;
    }
    if (has_phrase(n, "ce faci") && words <= 4) {
        out->text = "Ma uit in jur si invat."; out->mood = 3;
        out->action = ACT_NONE; return LOCAL_HANDLED;
    }
    if (has_phrase(n, "clipeste") || has_phrase(n, "clipit")) {
        out->text = "Clipesc."; out->mood = 1;
        out->action = ACT_BLINK; return LOCAL_HANDLED;
    }
    if ((has_phrase(n, "uita te") || has_phrase(n, "uito te") || has_phrase(n, "priveste ma")) &&
        !has_phrase(n, "nu uita te")) {
        out->text = "Te privesc."; out->mood = 0;
        out->action = ACT_ATTENTION; return LOCAL_HANDLED;
    }
    if (has_phrase(n, "fa o pauza") || has_phrase(n, "odihneste te")) {
        out->text = "Pauza scurta..."; out->mood = 5;
        out->action = ACT_PAUSE; out->param = 30; return LOCAL_HANDLED;
    }
    if (has_phrase(n, "mod noapte")) {
        out->text = "Noapte buna."; out->mood = 6;
        out->action = ACT_NIGHT; return LOCAL_HANDLED;
    }
    // destructive: only as a short command that starts with it ("cum sterg wifi-ul?" must not wipe the settings)
    if (words <= 5 && (starts_phrase(n, "reset wifi") || starts_phrase(n, "sterge wifi") ||
                       starts_phrase(n, "sterge datele wifi"))) {
        out->text = "Sterg datele WiFi si repornesc."; out->mood = 7;
        out->action = ACT_RESET_WIFI; return LOCAL_HANDLED;
    }
    // "ce temperatura e afara" goes to the AI; only questions about the robot report the chip temperature
    if (n == "temperatura" || has_phrase(n, "temperatura ta") || has_phrase(n, "ce temperatura ai") ||
        has_word_prefix(n, "temperatura robot") || has_word_prefix(n, "temperatura cip") ||
        has_word_prefix(n, "temperatura procesor") || has_phrase(n, "temperatura soc")) {
        out->text = NULL; out->mood = 3;
        out->action = ACT_TEMP; return LOCAL_HANDLED;
    }
    if ((has_phrase(n, "cine esti") || has_phrase(n, "ce esti")) && words <= 4) {
        out->text = "Sunt Deskbot. Am ochi mari, dar nu am glas."; out->mood = 0;
        out->action = ACT_NONE; return LOCAL_HANDLED;
    }
    if (has_phrase(n, "care e ip") || has_phrase(n, "ce ip am")) {
        out->text = NULL; out->mood = 0;
        out->action = ACT_SHOW_IP; return LOCAL_HANDLED;
    }
    return LOCAL_NOT_FOUND;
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
    local_reply_t lr = {};
    local_result_t res = try_local_command(msg ? msg : "", &lr);
    if (res == LOCAL_NOT_FOUND) return false;

    if (res == LOCAL_NEED_VISION) {
        overlay_push(OVL_LOW, 2000, lr.text, lr.mood);
        if (out_text && out_cap > 0) snprintf(out_text, out_cap, "%s", lr.text ? lr.text : "");
        if (out_mood) *out_mood = lr.mood;
        if (need_vision) *need_vision = true;
        if (vision_mode) *vision_mode = (vision_mode_t)lr.param;
        return true;
    }

    char text_buf[96];
    if (lr.action == ACT_TEMP) {
        snprintf(text_buf, sizeof(text_buf), "SoC: %.1f C, cam %lu ms/60s",
                 thermal_soc_celsius(),
                 (unsigned long)thermal_cam_active_ms_recent());
    } else if (lr.action == ACT_SHOW_IP) {
        char ipbuf[24] = {0};
        net_ip(ipbuf, sizeof(ipbuf));
        snprintf(text_buf, sizeof(text_buf), "IP: %s", ipbuf);
    } else {
        snprintf(text_buf, sizeof(text_buf), "%s", lr.text ? lr.text : "");
    }
    overlay_prio_t prio = (lr.action == ACT_SHOW_IP) ? OVL_HIGH : OVL_LOW;
    uint32_t ttl        = (lr.action == ACT_SHOW_IP) ? 5000 : 4000;
    overlay_push(prio, ttl, text_buf, lr.mood);

    bool state_handled = false;
    switch (lr.action) {
        case ACT_ATTENTION:  behavior_resume(); behavior_trigger_attention(0, 0); state_handled = true; break;
        case ACT_PAUSE:      behavior_pause(lr.param ? lr.param : 30); state_handled = true; break;
        case ACT_NIGHT:      behavior_pause(3600); state_handled = true; break;
        case ACT_RESET_WIFI:
            config_erase_key("ssid");
            config_erase_key("pass");
            vTaskDelay(pdMS_TO_TICKS(300));
            esp_restart();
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

static const char *TAG = "ai";
static int cSTT = 0, cChat = 0, cVision = 0, cBackup = 0;
void ai_stats(int *a, int *b, int *c, int *d) { *a = cSTT; *b = cChat; *c = cVision; *d = cBackup; }

static const char *GROQ_CHAT   = "https://api.groq.com/openai/v1/chat/completions";
static const char *GROQ_STT    = "https://api.groq.com/openai/v1/audio/transcriptions";
static const char *GROQ_MODELS = "https://api.groq.com/openai/v1/models";
static const char *GEM_CHAT    = "https://generativelanguage.googleapis.com/v1beta/openai/chat/completions";
static const char *GEM_MODELS   = "https://generativelanguage.googleapis.com/v1beta/models?pageSize=100";
// Active models: safe defaults here, replaced at boot by ai_autodetect() with what your keys can really use.
// Checked December 2026. Gemini Flash-Lite goes first: it has the biggest free quota and also does the speech-to-text.
static char gGroqChat[64]   = "openai/gpt-oss-120b";
static char gGroqFast[64]   = "openai/gpt-oss-20b";
static char gGroqVision[96] = "qwen/qwen3.8-27b";
static char gGemMain[64]    = "gemini-3.5-flash-lite";
static char gGemBackup[64]  = "gemini-3.8-flash";
static const char *GROQ_MODEL_CHAT      = gGroqChat;
static const char *GROQ_MODEL_CHAT_FAST = gGroqFast;
static const char *GROQ_MODEL_VISION    = gGroqVision;
static const char *GEM_MODEL_MAIN       = gGemMain;
static const char *GEM_MODEL_BACKUP     = gGemBackup;
static std::string gemUrl(const char *model) { return std::string("https://generativelanguage.googleapis.com/v1beta/models/") + model + ":generateContent"; }
// Gemini 3+ Flash/Pro think before answering: ask for little. Flash-Lite already thinks minimally; 2.5 has no thinkingLevel.
static bool geminiWantsLowThinking(const char *model) {
  return strncmp(model, "gemini-", 7) == 0 && atoi(model + 7) >= 3 && !strstr(model, "lite");
}

static const char *SYS_PROMPT =
  "Esti un robot mic de birou, prietenos. Raspunde in romana, in maximum doua propozitii scurte, "
  "fara emoji si fara liste. Incepe raspunsul cu una din etichetele [happy] [neutral] [think] [sad].";

static std::vector<std::pair<std::string, std::string>> hist;

static esp_err_t onHttp(esp_http_client_event_t *e) {
  if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data_len > 0) {
    std::string *s = (std::string *)e->user_data;
    if (s->size() + (size_t)e->data_len <= 131072u) {
      s->append((const char *)e->data, e->data_len);
    }
  }
  return ESP_OK;
}

static int httpReq(esp_http_client_method_t method, const char *url, const char *ctype,
                   const char *auth, const char *googKey,
                   const uint8_t *body, size_t len, int timeoutMs, std::string &resp) {
  net_wait_time(5000);
  resp.clear();
  esp_http_client_config_t cfgH = {};
  cfgH.url = url;
  cfgH.method = method;
  cfgH.timeout_ms = timeoutMs;
  cfgH.crt_bundle_attach = esp_crt_bundle_attach;
  cfgH.event_handler = onHttp;
  cfgH.user_data = &resp;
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
  int code = (e == ESP_OK) ? esp_http_client_get_status_code(cl) : -1;
  esp_http_client_cleanup(cl);
  return code;
}

static int httpPost(const char *url, const char *ctype, const char *auth, const char *googKey,
                    const uint8_t *body, size_t len, std::string &resp) {
  return httpReq(HTTP_METHOD_POST, url, ctype, auth, googKey, body, len, 30000, resp);
}

static int httpGet(const char *url, const char *auth, const char *googKey, std::string &resp) {
  return httpReq(HTTP_METHOD_GET, url, nullptr, auth, googKey, nullptr, 0, 8000, resp);
}

static std::string codeMsg(int code, const char *src) {
  if (code == 429) return "Limita API atinsa";
  if (code == 200) return "Nu am inteles raspunsul";
  if (code == -2) return "Memorie insuficienta";
  if (code == 401 || code == 403) return src ? (std::string("Cheie ") + src + " gresita") : "Cheie API gresita";
  if (code <= 0) return "Nu am internet";
  return src ? (std::string(src) + " API " + std::to_string(code)) : ("Eroare API " + std::to_string(code));
}

static std::string b64enc(const uint8_t *d, size_t n) {
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  o.reserve(((n + 2) / 3) * 4);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = ((uint32_t)d[i] << 16) |
                 ((i + 1 < n ? (uint32_t)d[i + 1] : 0) << 8) |
                 (i + 2 < n ? (uint32_t)d[i + 2] : 0);
    o.push_back(T[(v >> 18) & 63]);
    o.push_back(T[(v >> 12) & 63]);
    o.push_back(i + 1 < n ? T[(v >> 6) & 63] : '=');
    o.push_back(i + 2 < n ? T[v & 63] : '=');
  }
  return o;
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
  uint8_t *buf = (uint8_t *)heap_caps_malloc(total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!buf) buf = (uint8_t *)malloc(total);
  if (!buf) { code = -2; return false; }

  memcpy(buf, head.data(), head.size());
  wavHeader(buf + head.size(), (uint32_t)dl);
  memcpy(buf + head.size() + 44, pcm, dl);
  memcpy(buf + head.size() + 44 + dl, tail.data(), tail.size());

  std::string auth = std::string("Bearer ") + key;
  std::string ctype = "multipart/form-data; boundary=" + bnd;
  std::string resp;
  code = httpPost(GROQ_STT, ctype.c_str(), auth.c_str(), nullptr, buf, total, resp);
  free(buf);
  if (code != 200) { ESP_LOGW(TAG, "Groq STT HTTP %d: %.120s", code, resp.c_str()); return false; }

  cJSON *j = cJSON_Parse(resp.c_str());
  if (!j) return false;
  cJSON *t = cJSON_GetObjectItem(j, "text");
  if (cJSON_IsString(t)) text = t->valuestring;
  cJSON_Delete(j);
  trim_str(text);
  return true;
}

static bool sttGemini(const char *model, const char *key, const int16_t *pcm, int n, std::string &text, int &code) {
  size_t dl = (size_t)n * 2, wlen = 44 + dl;
  uint8_t *wav = (uint8_t *)heap_caps_malloc(wlen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!wav) wav = (uint8_t *)malloc(wlen);
  if (!wav) { code = -2; return false; }
  wavHeader(wav, (uint32_t)dl);
  memcpy(wav + 44, pcm, dl);
  std::string b64 = b64enc(wav, wlen);
  free(wav);

  cJSON *root = cJSON_CreateObject();
  cJSON *cands = cJSON_AddArrayToObject(root, "contents");
  cJSON *item = cJSON_CreateObject();
  cJSON *parts = cJSON_AddArrayToObject(item, "parts");
  cJSON *p1 = cJSON_CreateObject();
  cJSON_AddStringToObject(p1, "text", "Transcrie exact ce se spune in romana sau engleza. Raspunde DOAR cu textul, fara comentarii.");
  cJSON_AddItemToArray(parts, p1);
  cJSON *p2 = cJSON_CreateObject();
  cJSON *inl = cJSON_AddObjectToObject(p2, "inline_data");
  cJSON_AddStringToObject(inl, "mime_type", "audio/wav");
  cJSON_AddStringToObject(inl, "data", b64.c_str());
  cJSON_AddItemToArray(parts, p2);
  cJSON_AddItemToArray(cands, item);
  cJSON *gcfg = cJSON_AddObjectToObject(root, "generationConfig");
  cJSON_AddNumberToObject(gcfg, "temperature", 0);
  cJSON_AddNumberToObject(gcfg, "maxOutputTokens", 2048);   // the limit includes thinking tokens
  if (geminiWantsLowThinking(model)) {
    cJSON *tc = cJSON_AddObjectToObject(gcfg, "thinkingConfig");
    cJSON_AddStringToObject(tc, "thinkingLevel", "LOW");
  }

  std::string url = gemUrl(model);
  std::string resp;
  for (;;) {
    char *body = cJSON_PrintUnformatted(root);
    if (!body) { code = -2; break; }
    code = httpPost(url.c_str(), "application/json", nullptr, key, (const uint8_t *)body, strlen(body), resp);
    cJSON_free(body);
    if (code == 400 && cJSON_GetObjectItem(gcfg, "thinkingConfig")) { cJSON_DeleteItemFromObject(gcfg, "thinkingConfig"); continue; }
    break;
  }
  cJSON_Delete(root);
  if (code != 200) { ESP_LOGW(TAG, "Gemini STT (%s) HTTP %d: %.180s", model, code, resp.c_str()); return false; }

  cJSON *j = cJSON_Parse(resp.c_str());
  if (!j) return false;
  cJSON *c0 = cJSON_GetArrayItem(cJSON_GetObjectItem(j, "candidates"), 0);
  cJSON *pa = cJSON_GetObjectItem(cJSON_GetObjectItem(c0, "content"), "parts");
  bool gotText = false;
  for (int i = 0, np = cJSON_GetArraySize(pa); i < np; i++) {
    cJSON *pt = cJSON_GetArrayItem(pa, i);
    cJSON *tx = cJSON_GetObjectItem(pt, "text");
    if (cJSON_IsString(tx) && !cJSON_IsTrue(cJSON_GetObjectItem(pt, "thought"))) { text += tx->valuestring; gotText = true; }
  }
  // no text and no normal stop (blocked, out of tokens): a failure, so the backup model is tried
  cJSON *fr = cJSON_GetObjectItem(c0, "finishReason");
  bool stopped = cJSON_IsString(fr) && strcmp(fr->valuestring, "STOP") == 0;
  cJSON_Delete(j);
  trim_str(text);
  if (!gotText && !stopped) { ESP_LOGW(TAG, "Gemini STT (%s): raspuns fara text", model); return false; }
  return true;
}

bool ai_stt(const deskbot_cfg_t *c, const int16_t *pcm, int n, std::string &text, std::string &err) {
  text.clear();
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  int code = 0;
  const char *src = nullptr;
  // Whisper is weak at Romanian: Gemini transcribes it much better, so it goes first whenever a Gemini key exists (Groq = backup).
  bool preferGem = c->gemini_key[0] != 0 || !c->groq_key[0];
  if (!preferGem) {
    cSTT++;
    src = "Groq";
    if (sttGroq(c->groq_key, pcm, n, text, code)) return true;
    if (c->gemini_key[0]) {
      cBackup++;
      src = "Gemini";
      if (sttGemini(GEM_MODEL_MAIN, c->gemini_key, pcm, n, text, code)) return true;
      if (sttGemini(GEM_MODEL_BACKUP, c->gemini_key, pcm, n, text, code)) return true;
    }
  } else {
    cSTT++;
    src = "Gemini";
    if (sttGemini(GEM_MODEL_MAIN, c->gemini_key, pcm, n, text, code)) return true;
    if (sttGemini(GEM_MODEL_BACKUP, c->gemini_key, pcm, n, text, code)) return true;
    if (c->groq_key[0]) {
      cBackup++;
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

static bool supportsReasoningParam(const char *model, bool isGroq) {
  if (!model) return false;
  if (isGroq) return strstr(model, "gpt-oss") != nullptr || strstr(model, "qwen") != nullptr;
  return geminiWantsLowThinking(model);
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
  return s;
}

static bool openaiChatAttempt(const char *url, const char *key, const char *model,
                              cJSON *msgs, std::string &reply, int &code, bool isGroq, bool useReasoning) {
  cJSON *req = cJSON_CreateObject();
  cJSON_AddStringToObject(req, "model", model);
  cJSON_AddNumberToObject(req, "max_tokens", isGroq ? 768 : 2048);   // includes the model's thinking
  cJSON_AddNumberToObject(req, "temperature", 0.6);
  if (useReasoning) {
    if (isGroq && strstr(model, "qwen")) {
      cJSON_AddStringToObject(req, "reasoning_effort", "none");
    } else {
      cJSON_AddStringToObject(req, "reasoning_effort", "low");
      if (isGroq) cJSON_AddBoolToObject(req, "include_reasoning", 0);   // gpt-oss does not take reasoning_format
    }
  }
  cJSON_AddItemToObject(req, "messages", cJSON_Duplicate(msgs, 1));
  char *body = cJSON_PrintUnformatted(req);
  cJSON_Delete(req);
  if (!body) { code = -2; return false; }

  std::string auth = std::string("Bearer ") + key;
  std::string resp;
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
  bool reason = supportsReasoningParam(model, isGroq);
  if (openaiChatAttempt(url, key, model, msgs, reply, code, isGroq, reason)) return true;
  if (reason && code == 400) {
    ESP_LOGI(TAG, "Retry %s fara reasoning params", model);
    return openaiChatAttempt(url, key, model, msgs, reply, code, isGroq, false);
  }
  return false;
}

static bool runDefaultChain(const deskbot_cfg_t *c, cJSON *msgs, std::string &reply, int &code,
                            const char *&src, bool vision, const char *preferProv) {
  bool tryGroqFirst = (strcmp(preferProv, "gemini") != 0) && c->groq_key[0];
  bool onlyProv = (strcmp(preferProv, "groq") == 0 || strcmp(preferProv, "gemini") == 0);
  if (tryGroqFirst) {
    src = "Groq";
    bool ok = openaiChat(GROQ_CHAT, c->groq_key, vision ? GROQ_MODEL_VISION : GROQ_MODEL_CHAT, msgs, reply, code, true);
    if (!ok && !vision) ok = openaiChat(GROQ_CHAT, c->groq_key, GROQ_MODEL_CHAT_FAST, msgs, reply, code, true);
    if (!ok && !onlyProv && c->gemini_key[0]) {
      cBackup++;
      src = "Gemini";
      ok = openaiChat(GEM_CHAT, c->gemini_key, GEM_MODEL_MAIN, msgs, reply, code, false);
      if (!ok) ok = openaiChat(GEM_CHAT, c->gemini_key, GEM_MODEL_BACKUP, msgs, reply, code, false);
    }
    return ok;
  }
  if (c->gemini_key[0]) {
    src = "Gemini";
    bool ok = openaiChat(GEM_CHAT, c->gemini_key, GEM_MODEL_MAIN, msgs, reply, code, false);
    if (!ok) ok = openaiChat(GEM_CHAT, c->gemini_key, GEM_MODEL_BACKUP, msgs, reply, code, false);
    if (!ok && !onlyProv && c->groq_key[0]) {
      cBackup++;
      src = "Groq";
      ok = openaiChat(GROQ_CHAT, c->groq_key, vision ? GROQ_MODEL_VISION : GROQ_MODEL_CHAT, msgs, reply, code, true);
      if (!ok && !vision) ok = openaiChat(GROQ_CHAT, c->groq_key, GROQ_MODEL_CHAT_FAST, msgs, reply, code, true);
    }
    return ok;
  }
  return false;
}

bool ai_chat(const deskbot_cfg_t *c, const std::string &user, std::string &reply, std::string &err) {
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  cJSON *msgs = cJSON_CreateArray();
  auto addMsg = [&](const char *role, const char *txt) {
    cJSON *o = cJSON_CreateObject();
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
  cChat++;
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
    if (!ok && (strcmp(prov, "auto") == 0 || code == 400 || code == 404)) {
      // also when the chosen model was retired (400 / 404): the chain stays on the forced provider
      cBackup++;
      ok = runDefaultChain(c, msgs, reply, code, src, false, prov);
    }
  } else {
    if (strcmp(prov, "groq") == 0 && !c->groq_key[0]) { code = 401; src = "Groq"; }
    else if (strcmp(prov, "gemini") == 0 && !c->gemini_key[0]) { code = 401; src = "Gemini"; }
    else ok = runDefaultChain(c, msgs, reply, code, src, false, prov);
  }

  cJSON_Delete(msgs);
  if (!ok) { err = codeMsg(code, src); return false; }

  hist.push_back({"user", user});
  hist.push_back({"assistant", reply});
  if (hist.size() > 6) hist.erase(hist.begin(), hist.begin() + 2);
  return true;
}

bool ai_vision(const deskbot_cfg_t *c, const uint8_t *jpg, size_t len, const std::string &question, std::string &reply, std::string &err) {
  if (!c->groq_key[0] && !c->gemini_key[0]) { err = "Lipseste cheia API"; return false; }
  std::string dataUrl = "data:image/jpeg;base64," + b64enc(jpg, len);

  cJSON *msgs = cJSON_CreateArray();
  cJSON *u = cJSON_CreateObject();
  cJSON_AddStringToObject(u, "role", "user");
  cJSON *content = cJSON_AddArrayToObject(u, "content");
  cJSON *p1 = cJSON_CreateObject();
  cJSON_AddStringToObject(p1, "type", "text");
  std::string q = question + " Raspunde in romana in 1-2 propozitii scurte si incepe cu [happy] [neutral] [think] sau [sad].";
  cJSON_AddStringToObject(p1, "text", q.c_str());
  cJSON_AddItemToArray(content, p1);
  cJSON *p2 = cJSON_CreateObject();
  cJSON_AddStringToObject(p2, "type", "image_url");
  cJSON *iu = cJSON_AddObjectToObject(p2, "image_url");
  cJSON_AddStringToObject(iu, "url", dataUrl.c_str());
  cJSON_AddItemToArray(content, p2);
  cJSON_AddItemToArray(msgs, u);

  int code = 0;
  const char *src = nullptr;
  bool ok = false;
  cVision++;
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
    if (!ok && (strcmp(prov, "auto") == 0 || code == 400 || code == 404)) {
      // also when the chosen model was retired (400 / 404): the chain stays on the forced provider
      cBackup++;
      ok = runDefaultChain(c, msgs, reply, code, src, true, prov);
    }
  } else {
    if (strcmp(prov, "groq") == 0 && !c->groq_key[0]) { code = 401; src = "Groq"; }
    else if (strcmp(prov, "gemini") == 0 && !c->gemini_key[0]) { code = 401; src = "Gemini"; }
    else ok = runDefaultChain(c, msgs, reply, code, src, true, prov);
  }

  cJSON_Delete(msgs);
  if (!ok) { err = codeMsg(code, src); return false; }
  return true;
}

static bool hasPrefix(const char *s, const char *p) { return s && strncmp(s, p, strlen(p)) == 0; }

static void addUnique(std::vector<std::string> &v, const std::string &id) {
  if (id.empty() || id.size() >= 64) return;
  for (const auto &x : v) {
    if (x == id) return;
  }
  v.push_back(id);
}

// What the keys can really use, from the providers' live lists (a list stays empty when it cannot be fetched).
static void fetchModelLists(const deskbot_cfg_t *c, std::vector<std::string> &groqList, std::vector<std::string> &gemList) {
  if (c->groq_key[0]) {
    std::string resp;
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
      }
    } else {
      ESP_LOGW(TAG, "Groq /models HTTP %d", code);
    }
  }
  if (c->gemini_key[0]) {
    std::string resp;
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
          if (canGen) addUnique(gemList, id);
        }
        cJSON_Delete(j);
      }
    } else {
      ESP_LOGW(TAG, "Gemini /models HTTP %d", code);
    }
  }
}

bool ai_list_models(const deskbot_cfg_t *c, std::string &jsonOut) {
  std::vector<std::string> groqList, gemList;
  fetchModelLists(c, groqList, gemList);
  bool fetchedGroq = !groqList.empty(), fetchedGem = !gemList.empty();
  if (!fetchedGroq) {
    addUnique(groqList, GROQ_MODEL_CHAT);
    addUnique(groqList, GROQ_MODEL_CHAT_FAST);
    addUnique(groqList, GROQ_MODEL_VISION);
  }
  if (!fetchedGem) {
    addUnique(gemList, GEM_MODEL_MAIN);
    addUnique(gemList, GEM_MODEL_BACKUP);
  }

  std::sort(groqList.begin(), groqList.end());
  std::sort(gemList.begin(), gemList.end());

  cJSON *root = cJSON_CreateObject();
  cJSON_AddBoolToObject(root, "ok", true);
  cJSON_AddBoolToObject(root, "has_groq", c->groq_key[0] != '\0');
  cJSON_AddBoolToObject(root, "has_gemini", c->gemini_key[0] != '\0');
  cJSON_AddBoolToObject(root, "fetched_groq", fetchedGroq);
  cJSON_AddBoolToObject(root, "fetched_gemini", fetchedGem);
  cJSON_AddStringToObject(root, "provider", c->ai_provider[0] ? c->ai_provider : "auto");
  cJSON_AddStringToObject(root, "model", c->ai_model);
  cJSON_AddStringToObject(root, "vis_model", c->vis_model);

  cJSON *ga = cJSON_AddArrayToObject(root, "groq");
  for (const auto &m : groqList) cJSON_AddItemToArray(ga, cJSON_CreateString(m.c_str()));
  cJSON *ma = cJSON_AddArrayToObject(root, "gemini");
  for (const auto &m : gemList) cJSON_AddItemToArray(ma, cJSON_CreateString(m.c_str()));

  char *raw = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (!raw) return false;
  jsonOut = raw;
  cJSON_free(raw);
  return true;
}

// ---- boot: read the keys, ask both APIs which models they offer, pick the best free-tier-friendly ones ----
static bool inList(const std::vector<std::string> &v, const std::string &id) { for (const auto &x : v) if (x == id) return true; return false; }

// highest "gemini-<ver>-flash" (suffix "-flash" or "-flash-lite"); preferExact is chosen first when present
static std::string bestGeminiFlash(const std::vector<std::string> &v, const char *suffix, const char *preferExact) {
  if (inList(v, preferExact)) return preferExact;
  std::string best; float bestV = -1;
  for (const auto &id : v) {
    if (id.compare(0, 7, "gemini-") != 0) continue;
    char *end = nullptr;
    float ver = strtof(id.c_str() + 7, &end);
    if (end == id.c_str() + 7 || strcmp(end, suffix) != 0) continue;
    if (ver > bestV) { bestV = ver; best = id; }
  }
  return best;
}

void ai_autodetect(const deskbot_cfg_t *c) {
  if (!c->groq_key[0] && !c->gemini_key[0]) return;
  std::vector<std::string> groq, gem;
  fetchModelLists(c, groq, gem);
  bool fg = !groq.empty(), fm = !gem.empty();                // only trust a list that really came from the API

  if (fg) {
    static const char *chatPref[] = {"openai/gpt-oss-120b", "openai/gpt-oss-20b", "qwen/qwen3.8-27b"};
    std::string chat, fast;
    for (const char *p : chatPref) if (inList(groq, p)) { if (chat.empty()) chat = p; else if (fast.empty()) { fast = p; break; } }
    if (!chat.empty()) snprintf(gGroqChat, sizeof gGroqChat, "%s", chat.c_str());
    if (!fast.empty()) snprintf(gGroqFast, sizeof gGroqFast, "%s", fast.c_str());
    else if (!chat.empty()) snprintf(gGroqFast, sizeof gGroqFast, "%s", chat.c_str());
    std::string vis;
    if (inList(groq, "qwen/qwen3.8-27b")) vis = "qwen/qwen3.8-27b";
    if (vis.empty()) for (const auto &id : groq) if (id.find("vision") != std::string::npos || id.find("-vl") != std::string::npos) { vis = id; break; }
    if (!vis.empty()) snprintf(gGroqVision, sizeof gGroqVision, "%s", vis.c_str());
  }
  if (fm) {
    std::string mainM = bestGeminiFlash(gem, "-flash-lite", "gemini-3.5-flash-lite");
    std::string backup = bestGeminiFlash(gem, "-flash", "gemini-3.8-flash");
    if (mainM.empty()) mainM = backup;
    if (!mainM.empty()) {   // nothing usable listed: keep the built-in names
      snprintf(gGemMain, sizeof gGemMain, "%s", mainM.c_str());
      snprintf(gGemBackup, sizeof gGemBackup, "%s", !backup.empty() ? backup.c_str() : mainM.c_str());
    }
  }
  ESP_LOGI(TAG, "Modele active: groq chat=%s fast=%s vision=%s | gemini=%s rezerva=%s (liste live: groq=%d gemini=%d)",
           gGroqChat, gGroqFast, gGroqVision, gGemMain, gGemBackup, fg ? 1 : 0, fm ? 1 : 0);
}
