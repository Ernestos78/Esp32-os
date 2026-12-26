// SPDX-License-Identifier: GPL-3.0-or-later
// weather_net.h — blocking Open-Meteo fetch with a 15-minute RAM cache.
// Call only from the ask worker (never from the UI loop or the HTTP server task).
#pragma once
#include <string>

/* Always fills out_text with a short OLED answer or a clear error, and out_mood. */
void weather_answer(const char *city, bool temp_only, std::string &out_text, std::string &out_mood);
