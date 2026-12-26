// SPDX-License-Identifier: GPL-3.0-or-later
// weather.h — pure Open-Meteo formatting, cache policy and URL encoding.
// No ESP-IDF dependency so it can be tested on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string>

struct weather_now_t {
    float temp_c;
    float feels_c;
    float wind_kmh;
    int code;
    bool valid;
};

/* WMO weather code -> short Romanian description that fits the OLED. */
inline const char *weather_desc_ro(int code) {
    switch (code) {
        case 0:  return "senin";
        case 1:  return "mai mult senin";
        case 2:  return "partial noros";
        case 3:  return "innorat";
        case 45: case 48: return "ceata";
        case 51: case 53: case 55: return "burnita";
        case 56: case 57: return "burnita inghetata";
        case 61: return "ploaie slaba";
        case 63: return "ploaie moderata";
        case 65: return "ploaie puternica";
        case 66: case 67: return "ploaie inghetata";
        case 71: return "ninsoare slaba";
        case 73: return "ninsoare moderata";
        case 75: return "ninsoare puternica";
        case 77: return "granule de zapada";
        case 80: return "averse slabe";
        case 81: return "averse moderate";
        case 82: return "averse puternice";
        case 85: case 86: return "averse de ninsoare";
        case 95: return "furtuna";
        case 96: case 99: return "furtuna cu grindina";
        default: return "vreme variabila";
    }
}

inline std::string weather_format(const std::string &city, const weather_now_t &w, bool temp_only) {
    if (!w.valid) return "Vremea nu e disponibila.";
    std::string c = city.empty() ? "Chisinau" : city;
    if (c.size() > 47) c.resize(47);
    char buf[192];
    if (temp_only) {
        snprintf(buf, sizeof(buf), "%s: %.1f C, resimtire %.1f C.",
                 c.c_str(), (double)w.temp_c, (double)w.feels_c);
    } else {
        snprintf(buf, sizeof(buf), "%s: %.1f C, %s, vant %.0f km/h.",
                 c.c_str(), (double)w.temp_c, weather_desc_ro(w.code), (double)w.wind_kmh);
    }
    return std::string(buf);
}

static const int64_t WEATHER_CACHE_TTL_MS = 15 * 60 * 1000;

inline bool weather_cache_fresh(int64_t fetched_at_ms, int64_t now_ms) {
    if (fetched_at_ms <= 0) return false;
    if (now_ms < fetched_at_ms) return false;
    return (now_ms - fetched_at_ms) < WEATHER_CACHE_TTL_MS;
}

inline std::string weather_url_encode(const std::string &s) {
    static const char HEX[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((char)c);
        } else {
            out.push_back('%');
            out.push_back(HEX[c >> 4]);
            out.push_back(HEX[c & 0x0F]);
        }
    }
    return out;
}
