// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "config.h"
#include "telemetry.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  char ip[24];
  char mdns[48];
  char ssid[CFG_STR_MAX];
  char mood[20];
  char subtitle[320];
  int rssi;
  int wake_mode;
  bool cam_ok;
  bool mic_ok;
  bool listening;
  bool busy;
  bool away;
  bool moving;
  bool pres_ok;
  int pres_diff;
  unsigned int pres_frames;
  float pres_x;
  float pres_y;
  unsigned int free_heap;
  unsigned int total_heap;
  unsigned int min_heap;
  unsigned int largest_heap;
  unsigned int free_psram;
  unsigned int total_psram;
  unsigned int min_psram;
  unsigned int largest_psram;
  unsigned int uptime_s;
  int reset_reason;
  char last_stage[32];
  bool sh1106;
  bool mirror;
  bool sub_on;
  bool ask_worker_ok;
  bool has_groq;
  bool has_gemini;
  bool has_mac;
  char ai_provider[16];
  char ai_model[64];
  char vis_model[64];
  int cam_mode;
  bool cam_sleeping;
  /* render health + power (prize-grade telemetry) */
  unsigned int fps;
  unsigned int frames_skipped;
  unsigned int stack_ui;
  unsigned int stack_mic;
  unsigned int stack_ask;
  unsigned int stack_cam;
  unsigned int stack_thermal;
  unsigned int brightness;
  int timer_left_s;
  int mic_level;            /* smoothed microphone loudness (0..32767) */
} deskbot_web_status_t;

typedef struct {
  float gx;
  float gy;
  float scale;
  float breath;
  float blink;
  bool spark;
  bool compact;
} deskbot_eyes_cfg_t;

typedef struct {
  void (*get_status)(deskbot_web_status_t *out);
  void (*set_mood)(const char *mood);
  void (*set_subtitle)(const char *text, const char *mood);
  void (*trigger_wake)(void);
  void (*trigger_show_ip)(void);
  /* false when the robot is busy or a queued message is already waiting (never overwrite) */
  bool (*queue_chat)(const char *message);
  void (*get_cfg)(deskbot_cfg_t *out);
  void (*set_model)(const char *provider, const char *model, const char *vis_model);
  void (*set_cam_mode)(int mode);
  void (*set_eyes)(const deskbot_eyes_cfg_t *cfg);
  bool (*exec_local)(const char *message, char *out_text, size_t out_cap, char *out_mood, size_t mood_cap);
  void (*get_telemetry)(telemetry_t *out);
  void (*set_brightness)(int percent);   /* 0..100 panel brightness ceiling */
  void (*play_anim)(int id);   /* AnimId, shown on the OLED */
} deskbot_web_hooks_t;

bool webserver_start(const deskbot_web_hooks_t *hooks);
void webserver_stop(void);
bool webserver_running(void);

#ifdef __cplusplus
}
#endif
