// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifndef DESKBOT_WAKEWORD
#define DESKBOT_WAKEWORD 1
#endif

#define DESKBOT_LICENSE "GPL-3.0-or-later"
#define DESKBOT_HOSTNAME "deskbot"

#define OLED_I2C_HZ 400000
#define RATE 16000
#define MAX_SECONDS 12
#define CFG_STR_MAX 128
#define CFG_PINS_MAX 96

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  char ssid[CFG_STR_MAX];
  char pass[CFG_STR_MAX];
  char groq_key[CFG_STR_MAX];
  char gemini_key[CFG_STR_MAX];
  char mac[32];
  char wx_city[48];       /* weather city (Open-Meteo), default Chisinau */
  char cam_pins[CFG_PINS_MAX];
  char low_pins[CFG_PINS_MAX];
  char high_pins[CFG_PINS_MAX];
  char ai_provider[16];
  char ai_model[64];
  char vis_model[64];
  int sda, scl;
  int sck, ws, sd;
  int wake;
  int sh1106;
  int mirror;
  int cam_mode;
} deskbot_cfg_t;

void config_load(deskbot_cfg_t *out);
bool config_set_str(const char *key, const char *val);
bool config_set_int(const char *key, int val);
/* Read one NVS key (namespace "deskbot") with a default when missing/corrupt. */
bool config_get_str(const char *key, char *out, size_t cap, const char *def);
int  config_get_int(const char *key, int def);
/* True for -1 (unused) and for GPIOs that are safe on this board; rejects
   flash/PSRAM, USB, UART0 and strapping pins. Inline so the pure camera/audio
   modules can validate pins without pulling in the NVS layer. */
static inline bool config_pin_valid(int v) {
  if (v == -1) return true;
  if (v < 1 || v > 48) return false;
  if (v == 19 || v == 20 || (v >= 26 && v <= 37) || v == 43 || v == 44 || v == 45 || v == 46) return false;
  return true;
}
/* Strict decimal parser for form values: rejects "41x", empty and overflow. */
bool config_parse_pin(const char *s, int *out);
bool config_erase_key(const char *key);
bool config_has_wifi(const deskbot_cfg_t *c);
void config_drive_pins(const deskbot_cfg_t *c);

/* Batch NVS API: scrie mai multe chei fără commit la fiecare;
   apelați config_begin_batch(), apoi config_set_str_batch()/config_set_int_batch(),
   apoi config_commit_batch(). Reduce drastic uzul flash. */
bool config_begin_batch(void);
bool config_commit_batch(void);
bool config_set_str_batch(const char *key, const char *val);
bool config_set_int_batch(const char *key, int val);

#ifdef __cplusplus
}
#endif
