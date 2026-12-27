// SPDX-License-Identifier: GPL-3.0-or-later
// remote.h — remote control over MQTT/TLS (esp-mqtt) for the device.
//
// Off by default. Settings live in NVS (mq_on, mq_host, mq_user, mq_pass,
// mq_dev); the password is write-only for the panel. The MQTT task only parses
// and queues one command; main.cpp's UI loop applies it. See remote_core.h for
// the pure rules (topics, limits, JSON schema, read-only chat rule).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "remote_core.h"

void remote_init(void);

/* Called from the UI loop every pass. Cheap; performs lifecycle work only
   when the state changes or a retry is due. `now_ms` is monotonic uptime in ms
   (same clock as esp_timer_get_time()/1000). */
void remote_tick(uint32_t now_ms, bool ai_busy, bool net_ok, bool time_ok);

/* Call right before an AI request starts. If internal RAM is low, MQTT is
   stopped (and the AI request keeps its memory); the UI loop reconnects later. */
void remote_ai_begin(void);

/* Takes the pending validated command for the UI loop (false if none). */
bool remote_poll_command(remote::Command *out);

/* Publishes the result of a command on deskbot/<device>/resp (QoS 1). */
void remote_send_reply(const char *id, bool ok, const char *text, const char *mood, const char *error);

/* Saves settings from the panel (NVS + runtime). `pass` "" keeps the stored
   password, "-" erases it. Returns false and writes a short code into `err`. */
bool remote_save(const char *host, const char *user, const char *pass,
                 const char *device_id, bool enabled, char *err, size_t errcap);

/* JSON for GET /api/remote (never includes the password, only has_pass). */
bool remote_status_json(char *out, size_t cap);
