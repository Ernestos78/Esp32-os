// SPDX-License-Identifier: GPL-3.0-or-later
// telemetry.h — one snapshot of the robot's health, rendered as JSON.
//
// Kept as a pure function (no ESP-IDF calls) so the exact bytes the panel and
// any external monitor see are covered by the host tests, including truncated
// buffers: a short buffer must still produce valid, NUL-terminated JSON.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t uptime_s;
    uint32_t dram_free;        /* internal RAM: stacks, Wi-Fi/LWIP, DMA */
    uint32_t dram_largest;     /* biggest contiguous internal block         */
    uint32_t dram_min;         /* lowest free level since boot (watermark)  */
    uint32_t psram_free;
    uint32_t psram_largest;
    uint32_t psram_total;
    int      rssi;
    int      thermal_state;    /* thermal_state(): 0 ok .. 3 critical       */
    float    soc_c;
    int      has_soc;          /* internal temperature sensor present       */
    uint32_t fps;              /* measured render rate                      */
    uint32_t frames;
    uint32_t frames_skipped;
    uint32_t stack_ui;         /* bytes left at the high-water mark         */
    uint32_t stack_mic;
    uint32_t stack_ask;
    uint32_t stack_cam;
    uint32_t stack_thermal;
    uint8_t  cam_mode;
    uint8_t  behavior;
    int32_t  timer_left_s;     /* -1 = no timer                             */
    uint8_t  brightness;       /* OLED contrast currently applied (0..255)  */
    uint32_t oled_pages;       /* I2C pages actually written (dirty-page diffing) */
} telemetry_t;

/* Appends with snprintf semantics and keeps the buffer terminated. */
static inline void telemetry_append(char *out, size_t cap, size_t *len, const char *fmt, ...) {
    if (!out || !len || *len >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + *len, cap - *len, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    *len += (size_t)n;
    if (*len >= cap) *len = cap - 1;   /* truncated: keep the last byte for '\0' */
}

/* Returns the number of characters that were written (excluding '\0'). */
static inline int telemetry_json(const telemetry_t *t, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    if (!t) return 0;
    /* Build the complete object first: a caller with a short buffer must get
       valid JSON (or "{}"), never a half-written object. The full payload is
       well under 1 KB even with maximum-length numbers. */
    char full[1024];
    size_t len = 0;
    full[0] = '\0';
    telemetry_append(full, sizeof(full), &len, "{\"uptime_s\":%lu", (unsigned long)t->uptime_s);
    telemetry_append(full, sizeof(full), &len, ",\"dram_free\":%lu", (unsigned long)t->dram_free);
    telemetry_append(full, sizeof(full), &len, ",\"dram_largest\":%lu", (unsigned long)t->dram_largest);
    telemetry_append(full, sizeof(full), &len, ",\"dram_min\":%lu", (unsigned long)t->dram_min);
    telemetry_append(full, sizeof(full), &len, ",\"psram_free\":%lu", (unsigned long)t->psram_free);
    telemetry_append(full, sizeof(full), &len, ",\"psram_largest\":%lu", (unsigned long)t->psram_largest);
    telemetry_append(full, sizeof(full), &len, ",\"psram_total\":%lu", (unsigned long)t->psram_total);
    telemetry_append(full, sizeof(full), &len, ",\"rssi\":%d", t->rssi);
    telemetry_append(full, sizeof(full), &len, ",\"thermal\":%d", t->thermal_state);
    if (t->has_soc && isfinite(t->soc_c))
        telemetry_append(full, sizeof(full), &len, ",\"soc_c\":%.1f", (double)t->soc_c);
    else
        telemetry_append(full, sizeof(full), &len, ",\"soc_c\":null");
    telemetry_append(full, sizeof(full), &len, ",\"fps\":%lu", (unsigned long)t->fps);
    telemetry_append(full, sizeof(full), &len, ",\"frames\":%lu", (unsigned long)t->frames);
    telemetry_append(full, sizeof(full), &len, ",\"frames_skipped\":%lu", (unsigned long)t->frames_skipped);
    telemetry_append(full, sizeof(full), &len, ",\"stack_ui\":%lu", (unsigned long)t->stack_ui);
    telemetry_append(full, sizeof(full), &len, ",\"stack_mic\":%lu", (unsigned long)t->stack_mic);
    telemetry_append(full, sizeof(full), &len, ",\"stack_ask\":%lu", (unsigned long)t->stack_ask);
    telemetry_append(full, sizeof(full), &len, ",\"stack_cam\":%lu", (unsigned long)t->stack_cam);
    telemetry_append(full, sizeof(full), &len, ",\"stack_thermal\":%lu", (unsigned long)t->stack_thermal);
    telemetry_append(full, sizeof(full), &len, ",\"cam_mode\":%u", (unsigned)t->cam_mode);
    telemetry_append(full, sizeof(full), &len, ",\"behavior\":%u", (unsigned)t->behavior);
    if (t->timer_left_s >= 0) telemetry_append(full, sizeof(full), &len, ",\"timer_left_s\":%ld", (long)t->timer_left_s);
    else                      telemetry_append(full, sizeof(full), &len, ",\"timer_left_s\":null");
    telemetry_append(full, sizeof(full), &len, ",\"brightness\":%u", (unsigned)t->brightness);
    telemetry_append(full, sizeof(full), &len, ",\"oled_pages\":%lu}", (unsigned long)t->oled_pages);

    const char *src = full;
    if (len >= sizeof(full) || len == 0 || full[len - 1] != '}') {
        /* Truncated by an unexpectedly long payload: never emit half an object. */
        src = "{}";
        len = 2;
    }
    if (len < cap) {
        memcpy(out, src, len + 1);
        return (int)len;
    }
    if (cap >= 3) {                     /* too small for the object: still valid JSON */
        out[0] = '{';
        out[1] = '}';
        out[2] = '\0';
        return 2;
    }
    return 0;
}
#ifdef __cplusplus
}
#endif
