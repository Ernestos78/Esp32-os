// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for telemetry.h: the /api/telemetry payload must always be valid,
// NUL-terminated JSON - even when the caller passes a tiny buffer.
#include "telemetry.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <cmath>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

static bool looks_like_json(const char *s) {
  size_t n = strlen(s);
  if (n < 2 || s[0] != '{' || s[n - 1] != '}') return false;
  int depth = 0; bool in_str = false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (c == '"') { in_str = !in_str; continue; }
    if (in_str) continue;
    if (c == '{') depth++;
    else if (c == '}') { depth--; if (depth < 0) return false; }
  }
  return depth == 0 && !in_str;
}

int main() {
  telemetry_t t = {};
  t.uptime_s = 3661; t.dram_free = 123456; t.dram_largest = 65536; t.dram_min = 40960;
  t.psram_free = 4000000; t.psram_largest = 3900000; t.psram_total = 8388608;
  t.rssi = -58; t.thermal_state = 1; t.soc_c = 61.5f; t.has_soc = 1;
  t.fps = 60; t.frames = 1000; t.frames_skipped = 3;
  t.stack_ui = 2048; t.stack_mic = 1500; t.stack_ask = 6000; t.stack_cam = 900; t.stack_thermal = 1200;
  t.cam_mode = 2; t.behavior = 1; t.timer_left_s = 5400; t.brightness = 207;

  char buf[1024];
  int n = telemetry_json(&t, buf, sizeof(buf));
  CHECK(n > 100, "full payload has content");
  CHECK((int)strlen(buf) == n, "returned length matches the buffer");
  CHECK(looks_like_json(buf), "payload is balanced JSON");
  CHECK(strstr(buf, "\"timer_left_s\":5400") != nullptr, "timer seconds present");
  CHECK(strstr(buf, "\"soc_c\":61.5") != nullptr, "soc rounded to one decimal");
  CHECK(strstr(buf, "\"fps\":60") != nullptr, "fps present");
  CHECK(strstr(buf, "\"stack_cam\":900") != nullptr, "stack watermark present");
  CHECK(strstr(buf, "nan") == nullptr && strstr(buf, "inf") == nullptr, "no nan/inf leaks");

  // no sensor / no timer -> JSON null, never a bogus number
  telemetry_t u = t;
  u.has_soc = 0; u.soc_c = NAN; u.timer_left_s = -1;
  n = telemetry_json(&u, buf, sizeof(buf));
  CHECK(looks_like_json(buf), "payload stays valid JSON");
  CHECK(strstr(buf, "\"soc_c\":null") != nullptr, "missing sensor -> null");
  CHECK(strstr(buf, "\"timer_left_s\":null") != nullptr, "no timer -> null");

  // sensor present but no sample yet: NAN must not leak as invalid JSON
  telemetry_t v = t;
  v.has_soc = 1; v.soc_c = NAN;
  telemetry_json(&v, buf, sizeof(buf));
  CHECK(looks_like_json(buf), "NAN reading keeps valid JSON");
  CHECK(strstr(buf, "\"soc_c\":null") != nullptr, "NAN reading -> null");

  // truncation: every buffer size must stay terminated and never overflow
  for (size_t cap = 1; cap <= 200; cap += 7) {
    char small[256];
    memset(small, 0xAA, sizeof(small));
    int w = telemetry_json(&t, small, cap);
    CHECK(w >= 0, "truncated call returns a length");
    CHECK(strlen(small) < cap || cap == 1, "buffer stays terminated");
    CHECK(small[(cap < sizeof(small) ? cap : sizeof(small)) - 1] == '\0' ||
          strlen(small) < cap, "no write past the cap");
    if (cap >= 3) CHECK(looks_like_json(small), "short buffer is valid JSON");
  }

  // defensive: NULL arguments must not crash
  CHECK(telemetry_json(nullptr, buf, sizeof(buf)) == 0, "null telemetry");
  CHECK(telemetry_json(&t, nullptr, 10) == 0, "null buffer");
  CHECK(telemetry_json(&t, buf, 0) == 0, "zero capacity");

  printf("\n-- test_telemetry: %d checks, %d failures\n", gCheck, gFail);
  if (gFail == 0) printf("JSON: %s\n", buf);
  return gFail ? 1 : 0;
}
