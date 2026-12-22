// Host tests for overlay.cpp: long AI answers must survive intact (the 95-char cut).
#include "overlay.h"
#include "esp_timer.h"
#include <cstdio>
#include <cstring>
#include <chrono>
#include <string>
#include <thread>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  overlay_init();
  overlay_t e{};

  // 1. a 200-char answer is stored whole (the old 96-byte buffer cut it at 95)
  std::string long_text(200, 'a');
  CHECK(overlay_push(OVL_NORMAL, 5000, long_text.c_str(), 2));
  CHECK(overlay_pop_current(&e));
  CHECK(strlen(e.text) == 200);

  // 2. over-long text is truncated safely, never overflowed
  std::string huge(1000, 'b');
  CHECK(overlay_push(OVL_NORMAL, 5000, huge.c_str(), 2));
  CHECK(overlay_pop_current(&e));
  CHECK(strlen(e.text) == OVL_TEXT_MAX - 1);

  // 3. highest priority first, newest first inside a priority
  CHECK(overlay_push(OVL_LOW, 5000, "low", 0));
  CHECK(overlay_push(OVL_HIGH, 5000, "high", 0));
  CHECK(overlay_pop_current(&e) && strcmp(e.text, "high") == 0);

  // 4. a LOW entry alone is still returned (best_prio init bug)
  CHECK(overlay_pop_current(&e) && strcmp(e.text, "low") == 0);

  // 5. invalid input is rejected
  CHECK(!overlay_push(OVL_LOW, 1000, nullptr, 0));
  CHECK(!overlay_push(OVL_LOW, 1000, "", 0));

  // 6. full queue: same/higher priority evicts the oldest, lower is refused
  for (int i = 0; i < OVL_CAPACITY; i++) CHECK(overlay_push(OVL_NORMAL, 5000, "x", 0));
  CHECK(overlay_push(OVL_NORMAL, 5000, "y", 0));
  CHECK(!overlay_push(OVL_LOW, 5000, "z", 0));
  CHECK(overlay_push(OVL_HIGH, 5000, "urgent", 0));
  bool saw_urgent = false;
  while (overlay_pop_current(&e)) if (strcmp(e.text, "urgent") == 0) saw_urgent = true;
  CHECK(saw_urgent);

  // 7. TTL expiry
  CHECK(overlay_push(OVL_NORMAL, 5, "scurt", 0));
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  overlay_tick();
  CHECK(!overlay_pop_current(&e));

  // 8. clear_low only drops low priority entries
  CHECK(overlay_push(OVL_LOW, 5000, "l", 0));
  CHECK(overlay_push(OVL_HIGH, 5000, "h", 0));
  overlay_clear_low();
  CHECK(overlay_pop_current(&e) && strcmp(e.text, "h") == 0);
  CHECK(!overlay_pop_current(&e));

  printf(fails ? "test_overlay: %d FAILURES\n" : "test_overlay: ALL OK\n", fails);
  return fails ? 1 : 0;
}
