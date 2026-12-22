// SPDX-License-Identifier: GPL-3.0-or-later
// thermal.h — SoC temperature sensor + camera duty-cycle guard
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    THERMAL_OK = 0,
    THERMAL_WARN,
    THERMAL_LIMIT,
    THERMAL_CRITICAL,
} thermal_state_t;

void            thermal_init(void);
thermal_state_t thermal_state(void);
float           thermal_soc_celsius(void);
const char     *thermal_state_name(thermal_state_t s);
void            thermal_cam_set_continuous(bool on);
bool            thermal_cam_allowed(const char **reason);          // may a single photo be taken now?
bool            thermal_cam_stream_allowed(const char **reason);   // may the continuous preview run now?
bool            thermal_cam_mark_active(void);
void            thermal_cam_mark_standby(void);
uint32_t        thermal_cam_active_ms_recent(void);

#ifdef __cplusplus
}
#endif
