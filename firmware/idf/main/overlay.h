// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OVL_LOW    = 0,
    OVL_NORMAL = 1,
    OVL_HIGH   = 2,
} overlay_prio_t;

#define OVL_TEXT_MAX 256   /* enough for a full 2-sentence AI answer (was 96 = cut at 95 chars) */
#define OVL_CAPACITY 8

typedef struct {
    char     text[OVL_TEXT_MAX];
    uint8_t  mood;
    uint8_t  prio;
    int64_t  created_ms;
    uint32_t ttl_ms;
} overlay_t;

void overlay_init(void);
bool overlay_push(overlay_prio_t prio, uint32_t ttl_ms, const char *text, uint8_t mood);
void overlay_clear_low(void);
void overlay_tick(void);
bool overlay_pop_current(overlay_t *out);

#ifdef __cplusplus
}
#endif
