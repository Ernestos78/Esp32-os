#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool display_init(int sda, int scl, bool sh1106);
bool display_ok(void);
void display_flush(const uint8_t *fb, bool force);

/* Contrast 0..255 (auto-dimming) and panel on/off, cached so the I2C bus is not
   used when nothing changes. */
void display_set_contrast(uint8_t value);
uint8_t display_contrast(void);
void display_power(bool on);

/* Cheap health counters for the telemetry: full frames pushed and I2C pages
   actually written (dirty-page diffing means a still face costs nothing). */
void display_stats(uint32_t *frames, uint32_t *pages);

#ifdef __cplusplus
}
#endif
