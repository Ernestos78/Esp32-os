// SPDX-License-Identifier: GPL-3.0-or-later
#include "weather_net.h"
#include "weather.h"
#include "net.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <string.h>
#include <algorithm>
#include <string>

static const char *TAG = "weather";

enum {
    WXERR_NONE = 0,
    WXERR_OFFLINE,
    WXERR_NOT_FOUND,
    WXERR_OTHER,
};

/* Only the ask worker calls weather_answer(), so this cache needs no mutex.
   It is small and lives in RAM; the city itself is persisted in NVS. */
static std::string s_geo_city, s_cache_city;
static float s_lat = 0.0f, s_lon = 0.0f;
static bool s_has_geo = false;
static weather_now_t s_data{};
static int64_t s_fetched_ms = 0;

static std::string clean_city(const char *city) {
    std::string c = city ? city : "";
    while (!c.empty() && (unsigned char)c.front() <= ' ') c.erase(0, 1);
    while (!c.empty() && (unsigned char)c.back() <= ' ') c.pop_back();
    if (c.size() > 47) c.resize(47);
    if (c.empty()) c = "Chisinau";
    return c;
}

struct HttpSink {
    std::string *body;
    bool overflow;
};

static esp_err_t http_event(esp_http_client_event_t *e) {
    if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data && e->data_len > 0) {
        HttpSink *sink = (HttpSink *)e->user_data;
        size_t add = (size_t)e->data_len;
        if (sink->body->size() + add > 16384u) {
            sink->overflow = true;
            return ESP_FAIL;
        }
        sink->body->append((const char *)e->data, add);
    }
    return ESP_OK;
}

static int http_get_json(const std::string &url, std::string &body) {
    if (!net_connected()) return -1;
    body.clear();
    HttpSink sink{&body, false};
    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.method = HTTP_METHOD_GET;
    cfg.timeout_ms = 6000;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = http_event;
    cfg.user_data = &sink;
    cfg.buffer_size = 2048;
    cfg.buffer_size_tx = 512;

    esp_http_client_handle_t cl = esp_http_client_init(&cfg);
    if (!cl) return -1;
    esp_http_client_set_header(cl, "User-Agent", "deskbot/1");
    esp_err_t err = esp_http_client_perform(cl);
    int code = (err == ESP_OK) ? esp_http_client_get_status_code(cl) : -1;
    esp_http_client_cleanup(cl);
    if (err != ESP_OK || sink.overflow) {
        ESP_LOGW(TAG, "HTTP request failed: %s", esp_err_to_name(err));
        return -1;
    }
    if (code != 200) ESP_LOGW(TAG, "HTTP %d from %s", code, url.c_str());
    return code;
}

static int geocode_city(const std::string &city, float *lat, float *lon) {
    std::string url = "https://geocoding-api.open-meteo.com/v1/search?name=" +
                      weather_url_encode(city) + "&count=1&language=ro&format=json";
    std::string body;
    int code = http_get_json(url, body);
    /* A failed request on a live link is an API error, not "no internet". */
    if (code < 0) return net_connected() ? WXERR_OTHER : WXERR_OFFLINE;
    if (code != 200) return WXERR_OTHER;

    cJSON *j = cJSON_Parse(body.c_str());
    if (!j) return WXERR_OTHER;
    cJSON *results = cJSON_GetObjectItem(j, "results");
    cJSON *first = cJSON_GetArrayItem(results, 0);
    cJSON *la = cJSON_GetObjectItem(first, "latitude");
    cJSON *lo = cJSON_GetObjectItem(first, "longitude");
    int err = WXERR_NOT_FOUND;
    if (cJSON_IsNumber(la) && cJSON_IsNumber(lo)) {
        *lat = (float)la->valuedouble;
        *lon = (float)lo->valuedouble;
        err = WXERR_NONE;
    }
    cJSON_Delete(j);
    return err;
}

static int fetch_weather(float lat, float lon, weather_now_t *out) {
    char url[256];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,apparent_temperature,weather_code,wind_speed_10m&timezone=auto",
             (double)lat, (double)lon);
    std::string body;
    int code = http_get_json(url, body);
    if (code < 0) return net_connected() ? WXERR_OTHER : WXERR_OFFLINE;
    if (code != 200) return WXERR_OTHER;

    cJSON *j = cJSON_Parse(body.c_str());
    if (!j) return WXERR_OTHER;
    cJSON *cur = cJSON_GetObjectItem(j, "current");
    cJSON *t = cJSON_GetObjectItem(cur, "temperature_2m");
    cJSON *f = cJSON_GetObjectItem(cur, "apparent_temperature");
    cJSON *wc = cJSON_GetObjectItem(cur, "weather_code");
    cJSON *wind = cJSON_GetObjectItem(cur, "wind_speed_10m");
    weather_now_t w{};
    bool ok = cJSON_IsNumber(t) && cJSON_IsNumber(f) && cJSON_IsNumber(wc) && cJSON_IsNumber(wind);
    if (ok) {
        w.temp_c = (float)t->valuedouble;
        w.feels_c = (float)f->valuedouble;
        w.wind_kmh = (float)wind->valuedouble;
        w.code = (int)(wc->valuedouble + (wc->valuedouble >= 0 ? 0.5 : -0.5));
        w.valid = true;
    }
    cJSON_Delete(j);
    if (!ok) return WXERR_OTHER;
    *out = w;
    return WXERR_NONE;
}

void weather_answer(const char *city, bool temp_only, std::string &out_text, std::string &out_mood) {
    std::string c = clean_city(city);
    int64_t now = esp_timer_get_time() / 1000;

    if (s_cache_city == c && s_data.valid && weather_cache_fresh(s_fetched_ms, now)) {
        out_text = weather_format(c, s_data, temp_only);
        out_mood = "neutral";
        return;
    }

    if (!net_connected()) {
        out_text = "Nu am internet pentru vreme.";
        out_mood = "sad";
        return;
    }

    if (!s_has_geo || s_geo_city != c) {
        float lat = 0.0f, lon = 0.0f;
        int ge = geocode_city(c, &lat, &lon);
        if (ge != WXERR_NONE) {
            if (ge == WXERR_OFFLINE) out_text = "Nu am internet pentru vreme.";
            else if (ge == WXERR_NOT_FOUND) out_text = "Nu am gasit orasul " + c + ".";
            else out_text = "Vremea nu raspunde acum.";
            out_mood = (ge == WXERR_NOT_FOUND) ? "think" : "sad";
            return;
        }
        s_geo_city = c;
        s_lat = lat;
        s_lon = lon;
        s_has_geo = true;
    }

    weather_now_t w{};
    int fe = fetch_weather(s_lat, s_lon, &w);
    if (fe != WXERR_NONE) {
        out_text = (fe == WXERR_OFFLINE) ? "Nu am internet pentru vreme." : "Vremea nu raspunde acum.";
        out_mood = "sad";
        return;
    }

    s_data = w;
    s_cache_city = c;
    s_fetched_ms = now;
    out_text = weather_format(c, w, temp_only);
    out_mood = "neutral";
}
