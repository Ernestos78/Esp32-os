// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the voice-command text helpers in textutil.h:
//   g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -I firmware/idf/main -o /tmp/test_text tools/test_text.cpp && /tmp/test_text
#include <stdio.h>
#include "textutil.h"

static int fails = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static long dur(const char *s) { return parse_duration_s(norm_text(s)); }

int main() {
  // word boundaries
  CHECK(has_phrase(norm_text("Ce oră e?"), "ce ora"));
  CHECK(!has_phrase(norm_text("ce oraș e asta"), "ce ora"));
  CHECK(!has_phrase(norm_text("ce iphone am"), "ce ip"));
  CHECK(!has_phrase(norm_text("ce facilități are"), "ce faci"));
  CHECK(has_word_prefix(norm_text("numără persoanele"), "numara persoane"));
  CHECK(starts_phrase("sterge wifi ul", "sterge wifi"));
  CHECK(!starts_phrase("cum sterge wifi ul", "sterge wifi"));
  CHECK(word_count("") == 0 && word_count("ce faci") == 2);

  // durations
  CHECK(dur("pune un timer de 10 minute") == 600);
  CHECK(dur("timer 30 de secunde") == 30);
  CHECK(dur("alarma 30min") == 1800);
  CHECK(dur("pune timer 5") == 300);
  CHECK(dur("pune un timer de cinci minute") == 300);
  CHECK(dur("douăzeci și cinci de minute") == 1500);
  CHECK(dur("patruzeci de secunde") == 40);
  CHECK(dur("peste o ora") == 3600);
  CHECK(dur("o oră și jumătate") == 5400);
  CHECK(dur("două ore și jumătate") == 9000);
  CHECK(dur("o ora si un sfert") == 4500);
  CHECK(dur("o ora si 30") == 5400);
  CHECK(dur("1 ora si 30 de minute") == 5400);
  CHECK(dur("un minut si jumatate") == 90);
  CHECK(dur("cinci minute si 30 de secunde") == 330);
  CHECK(dur("jumatate de ora") == 1800);
  CHECK(dur("o jumatate de ora") == 1800);
  CHECK(dur("un sfert de ora") == 900);
  CHECK(dur("trei sferturi de ora") == 2700);
  CHECK(dur("pune timer in jumatate") == 1800);
  CHECK(dur("trei ore") == 10800);
  CHECK(dur("pune o alarma") == 0);
  CHECK(dur("pune un timer") == 0);
  CHECK(dur("timer 99999999999 ore") > 24 * 3600);

  // clock times are not timers
  CHECK(is_clock_time(norm_text("pune alarma la ora 7")));
  CHECK(is_clock_time(norm_text("alarma la 7")));
  CHECK(is_clock_time(norm_text("alarma la sapte")));
  CHECK(!is_clock_time(norm_text("pune timer la 5 minute")));
  CHECK(!is_clock_time(norm_text("pune timer la douazeci si cinci de minute")));
  CHECK(!is_clock_time(norm_text("alarma peste 10 minute")));
  CHECK(!is_clock_time(norm_text("pune un timer de 10 minute")));

  CHECK(format_duration(600) == "10 min");
  CHECK(format_duration(5400) == "1 h 30 min");
  CHECK(format_duration(3600) == "1 ora");
  CHECK(format_duration(7200) == "2 ore");
  CHECK(format_duration(90) == "1 min 30 sec");
  CHECK(format_duration(45) == "45 sec");

  printf("%d/%d checks passed\n", total - fails, total);
  return fails ? 1 : 0;
}
