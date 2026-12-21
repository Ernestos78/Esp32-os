// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BEH_IDLE_WANDER = 0,
    BEH_ATTENTION_TURN,
    BEH_LISTENING,
    BEH_THINKING,
    BEH_PAUSED,
} behavior_state_t;

typedef struct {
    uint8_t mood;
    int8_t  gaze_x;
    int8_t  gaze_y;
    uint8_t dim;
} behavior_frame_t;

void            behavior_init(void);
void            behavior_tick(behavior_frame_t *out);
void            behavior_trigger_attention(int8_t gaze_x, int8_t gaze_y);
void            behavior_on_mic_trigger(void);
void            behavior_on_ai_start(void);
void            behavior_on_ai_done(void);
void            behavior_on_mood(uint8_t mood_id);
void            behavior_pause(uint32_t seconds);
void            behavior_resume(void);
behavior_state_t behavior_state(void);
const char     *behavior_state_name(behavior_state_t s);

#ifdef __cplusplus
}
#endif
