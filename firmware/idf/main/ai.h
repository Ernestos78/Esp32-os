#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include "config.h"
#include "mem.h"

typedef enum {
    VISION_SEE    = 0,
    VISION_READ   = 1,
    VISION_DEFECT = 2,
    VISION_COUNT  = 3,
} vision_mode_t;

const char *ai_vision_prompt(vision_mode_t mode);
/* Routes cJSON allocations to PSRAM (call once at boot). */
void ai_mem_init(void);
/* Erase the stored WiFi credentials and restart. Only the confirmation path
   (main.cpp, after a clear "da") may call this. */
void ai_erase_wifi_credentials(void);
bool ai_dispatch_local(const char *msg, char *out_text, size_t out_cap, uint8_t *out_mood, bool *need_vision, vision_mode_t *vision_mode);
bool ai_stt(const deskbot_cfg_t *c, const int16_t *pcm, int n, std::string &text, std::string &err);
bool ai_chat(const deskbot_cfg_t *c, const std::string &user, std::string &reply, std::string &err);
bool ai_vision(const deskbot_cfg_t *c, const uint8_t *jpg, size_t len, const std::string &question, std::string &reply, std::string &err);
// Boot: lists the models your keys can use and picks the best ones (falls back to safe defaults if the lists cannot be fetched).
void ai_autodetect(const deskbot_cfg_t *c);
bool ai_list_models(const deskbot_cfg_t *c, mem::PsString &jsonOut);
/* Same JSON as ai_list_models() but never blocks on the network: it returns the
   cache filled by the boot detection, or the built-in defaults. Safe to call
   from the HTTP server task. */
bool ai_models_cached(const deskbot_cfg_t *c, mem::PsString &jsonOut);
void ai_stats(int *stt, int *chat, int *vision, int *backup);
/* Real inference HTTP POST attempts since boot (includes retries and 4xx answers). */
int ai_http_requests(void);
/* Groq x-ratelimit-remaining-day from the last response, or -1 if not seen yet. */
int ai_groq_remaining_day(void);
