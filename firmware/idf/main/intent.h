// SPDX-License-Identifier: GPL-3.0-or-later
// intent.h — offline (no cloud) intent matching for spoken/typed commands.
// Pure logic: no ESP-IDF dependency, so it can be unit-tested on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INTENT_NONE = 0,
    INTENT_VISION_SEE,
    INTENT_VISION_READ,
    INTENT_VISION_COUNT,
    INTENT_VISION_DEFECT,
    INTENT_SMALL_TALK,      /* "ce faci" */
    INTENT_BLINK,
    INTENT_ATTENTION,
    INTENT_PAUSE,
    INTENT_NIGHT,
    INTENT_RESET_WIFI,      /* destructive: credentials are erased */
    INTENT_TEMP,            /* internal SoC temperature, not the weather */
    INTENT_SHOW_IP,
    INTENT_WHO_ARE_YOU,
} local_intent_t;

typedef struct {
    local_intent_t intent;
    const char    *text;        /* static reply, may be NULL */
    uint8_t        mood;        /* mood id (see MOOD_TAGS in ai.cpp) */
    uint8_t        vision_mode; /* valid for INTENT_VISION_* */
    uint32_t       param;       /* seconds for INTENT_PAUSE */
} local_intent_reply_t;

/* Returns INTENT_NONE when the message must go to the cloud AI. */
local_intent_t intent_classify(const char *msg, local_intent_reply_t *out);
/* Wake-on-LAN fires only on an affirmative imperative, never on negations or questions. */
bool wol_command_request(const char *msg);

#ifdef __cplusplus
}
#endif
