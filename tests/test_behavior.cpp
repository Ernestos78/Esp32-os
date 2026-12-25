// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for behavior.cpp: pause/night mode must survive presence, and an
// AI round-trip must return to the pause state it interrupted.
#include "behavior.h"
#include <cstdio>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

int main() {
  behavior_init();

  behavior_frame_t f = {};
  behavior_tick(&f);
  CHECK(behavior_state() == BEH_IDLE_WANDER, "starts in idle wander");
  CHECK(f.dim == 0, "idle is not dim");

  behavior_pause(3600);
  behavior_tick(&f);
  CHECK(behavior_state() == BEH_PAUSED, "pause enters PAUSED");
  CHECK(f.dim == 1, "paused face is dim");

  // Presence / mood must not cancel an explicit night mode.
  behavior_trigger_attention(2, 1);
  CHECK(behavior_state() == BEH_PAUSED, "presence keeps night mode paused");
  behavior_on_mood(1);
  CHECK(behavior_state() == BEH_PAUSED, "mood keeps night mode paused");

  // A spoken wake word temporarily listens, then restores the active pause.
  behavior_on_mic_trigger();
  CHECK(behavior_state() == BEH_LISTENING, "mic trigger wakes listening");
  behavior_on_ai_start();
  CHECK(behavior_state() == BEH_THINKING, "AI start after mic trigger is thinking");
  behavior_on_ai_done();
  CHECK(behavior_state() == BEH_PAUSED, "AI done after mic trigger restores pause");

  // An AI call that started while paused must restore the pause afterwards.
  behavior_on_ai_start();
  CHECK(behavior_state() == BEH_THINKING, "AI start is thinking");
  behavior_on_ai_done();
  CHECK(behavior_state() == BEH_PAUSED, "AI done restores pause");

  behavior_resume();
  CHECK(behavior_state() == BEH_IDLE_WANDER, "resume leaves pause");

  // A zero-length pause must expire on the next tick, not stick forever.
  behavior_pause(0);
  behavior_tick(&f);
  CHECK(behavior_state() == BEH_IDLE_WANDER, "zero pause expires");

  printf("\n-- test_behavior: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
