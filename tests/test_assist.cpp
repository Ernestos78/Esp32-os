// Host tests for fixed alarm + weather command understanding (assist.cpp/weather.h).
#include "assist.h"
#include "weather.h"
#include <cstdio>
#include <string>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void test_alarm_parse() {
    auto p = [](const char *s) { return assist_parse(s); };

    assist_cmd_t c = p("pune alarma la 7:30");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 30 && c.daily);
    c = p("pune alarma la 07:30");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 30);
    c = p("trezeste-ma la sapte");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 0 && c.daily);
    c = p("trezește-mă la șapte");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 0);
    c = p("trezeste ma la sapte si jumatate");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 30);
    c = p("pune alarma la ora 19:45");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 19 && c.minute == 45);
    c = p("pune alarma la 7 seara");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 19 && c.minute == 0);
    c = p("pune alarma la 7 30");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 30);
    c = p("pune alarma la sapte si un sfert");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 7 && c.minute == 15);
    c = p("pune alarma la 7:30 zilnic");
    CHECK(c.kind == ASSIST_ALARM_SET && c.daily);
    c = p("pune alarma la 7:30 o data");
    CHECK(c.kind == ASSIST_ALARM_SET && !c.daily);
    c = p("pune alarma la 7:30 doar o data");
    CHECK(c.kind == ASSIST_ALARM_SET && !c.daily);
    c = p("pune alarma la 7:30 maine");
    CHECK(c.kind == ASSIST_ALARM_SET && !c.daily && c.tomorrow);
    c = p("pune alarma mâine la 7");
    CHECK(c.kind == ASSIST_ALARM_SET && !c.daily && c.tomorrow && c.hour == 7);
    c = p("pune alarma la 7 o data");
    CHECK(c.kind == ASSIST_ALARM_SET && !c.daily && !c.tomorrow);   // may ring today
    c = p("pune alarma la 7 zilnic");
    CHECK(c.kind == ASSIST_ALARM_SET && c.daily && !c.tomorrow);
    c = p("pune alarma la douazeci si trei si cincizeci");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 23 && c.minute == 50);

    CHECK(p("anuleaza alarma").kind == ASSIST_ALARM_CANCEL);
    CHECK(p("anulează alarma").kind == ASSIST_ALARM_CANCEL);
    CHECK(p("opreste alarma").kind == ASSIST_ALARM_RING_STOP);
    CHECK(p("oprește alarma").kind == ASSIST_ALARM_RING_STOP);
    CHECK(p("la cat e alarma").kind == ASSIST_ALARM_QUERY);
    CHECK(p("la ce ora e alarma").kind == ASSIST_ALARM_QUERY);
    CHECK(p("cand suna alarma").kind == ASSIST_ALARM_QUERY);
    CHECK(assist_ring_stop_phrase("gata"));
    CHECK(assist_ring_stop_phrase("stop"));
    CHECK(assist_ring_stop_phrase("opreste alarma"));
    CHECK(!assist_ring_stop_phrase("pune alarma la 7"));

    /* Phrases that must NOT arm, cancel or stop anything. */
    CHECK(p("").kind == ASSIST_NONE);
    CHECK(p(nullptr).kind == ASSIST_NONE);
    CHECK(p("nu pune alarma la 7:30").kind == ASSIST_NONE);
    CHECK(p("nu ma trezi la sapte").kind == ASSIST_NONE);
    CHECK(p("nu anula alarma").kind == ASSIST_NONE);
    CHECK(p("nu anuleaza alarma").kind == ASSIST_NONE);
    CHECK(p("nu opreste alarma").kind == ASSIST_NONE);
    CHECK(p("cum se pune alarma la 7:30").kind == ASSIST_NONE);
    CHECK(p("cum se anuleaza alarma").kind == ASSIST_NONE);
    CHECK(p("cum opresc alarma").kind == ASSIST_NONE);
    CHECK(p("cum opreste alarma").kind == ASSIST_NONE);
    CHECK(p("pot sa anulez alarma").kind == ASSIST_NONE);
    CHECK(p("ce face alarma").kind == ASSIST_NONE);
    CHECK(p("alarma de pe telefon suna la 7").kind == ASSIST_NONE);
    CHECK(p("trezeste PC-ul").kind == ASSIST_NONE);       /* Wake-on-LAN, not alarm */
    CHECK(p("trezeste-ma").kind == ASSIST_NONE);          /* no clock time */
    CHECK(p("pune alarma").kind == ASSIST_NONE);          /* no clock time */
    CHECK(p("pune alarma la 25:00").kind == ASSIST_NONE);
    CHECK(p("pune alarma la 7:99").kind == ASSIST_NONE);
    CHECK(p("pune alarma la 5 minute").kind == ASSIST_NONE);   /* relative timer */
    CHECK(p("pune timer la 5 minute").kind == ASSIST_NONE);
    CHECK(p("alarma 30 secunde").kind == ASSIST_NONE);
    CHECK(p("povesteste despre alarma").kind == ASSIST_NONE);
    CHECK(p("la cat e vremea").kind == ASSIST_NONE);

    /* Invalid clock values are marked bad_time so the caller answers an error
       and never falls through to the relative timer. */
    c = p("pune alarma la 25:00");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 24:00");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 7:60");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 7:3o");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 7:30:99");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la douazeci si cinci");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la sapte si saizeci");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 0 fara un sfert");
    CHECK(c.kind == ASSIST_NONE && c.bad_time);
    c = p("pune alarma la 5 minute");
    CHECK(c.kind == ASSIST_NONE && !c.bad_time);
    c = p("pune alarma la 5 de minute");
    CHECK(c.kind == ASSIST_NONE && !c.bad_time);
    c = p("alarma 30 secunde");
    CHECK(c.kind == ASSIST_NONE && !c.bad_time);
    c = p("cum se pune alarma la 25:00");
    CHECK(c.kind == ASSIST_NONE && !c.bad_time);
    c = p("nu pune alarma la 25:00");
    CHECK(c.kind == ASSIST_NONE && !c.bad_time);

    /* Bound values and "fara un sfert" (not a negation here) are valid. */
    c = p("pune alarma la 0:00");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 0 && c.minute == 0 && !c.bad_time);
    c = p("pune alarma la 23:59");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 23 && c.minute == 59);
    c = p("pune alarma la 7 fara un sfert");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 6 && c.minute == 45);
    c = p("pune alarma la sapte fara sfert");
    CHECK(c.kind == ASSIST_ALARM_SET && c.hour == 6 && c.minute == 45);
    CHECK(p("nu pune alarma la 7 fara un sfert").kind == ASSIST_NONE);
    CHECK(p("pune alarma fara cuvant la 7").kind == ASSIST_NONE);
}

static void test_alarm_schedule() {
    int32_t d1 = alarm_day_key(2026, 12, 26);
    int32_t d2 = alarm_day_key(2026, 12, 27);
    CHECK(d1 == 20261226);

    fixed_alarm_t a{};
    a.enabled = true; a.daily = true; a.hour = 7; a.minute = 30; a.last_day = 0;
    CHECK(fixed_alarm_due(a, 7, 30, d1));
    CHECK(!fixed_alarm_due(a, 7, 29, d1));
    CHECK(!fixed_alarm_due(a, 7, 31, d1));
    CHECK(!fixed_alarm_due(a, 8, 30, d1));
    fixed_alarm_mark_fired(a, d1);
    CHECK(a.enabled && a.daily && a.last_day == d1);
    CHECK(!fixed_alarm_due(a, 7, 30, d1));       /* once per day */
    CHECK(fixed_alarm_due(a, 7, 30, d2));        /* next day */

    fixed_alarm_t b{};
    b.enabled = true; b.daily = false; b.hour = 6; b.minute = 15;
    CHECK(fixed_alarm_due(b, 6, 15, d1));
    fixed_alarm_mark_fired(b, d1);
    CHECK(!b.enabled);
    CHECK(!fixed_alarm_due(b, 6, 15, d2));       /* one-shot stays off */

    fixed_alarm_t off{};
    off.enabled = false; off.daily = true; off.hour = 7; off.minute = 30;
    CHECK(!fixed_alarm_due(off, 7, 30, d1));
}

static void test_alarm_day() {
    int32_t today = alarm_day_key(2026, 12, 27);
    int32_t tomorrow = alarm_day_key(2026, 12, 28);

    /* Reported bug: "alarma maine la 7" said at 06:59 must NOT ring at 07:00
       the same morning; it rings once, tomorrow at 07:00. */
    int32_t d = fixed_alarm_pick_date(7, 0, 6, 59, today, tomorrow, /*force_tomorrow=*/true);
    CHECK(d == tomorrow);
    fixed_alarm_t a{};
    a.enabled = true; a.daily = false; a.hour = 7; a.minute = 0; a.date_key = d;
    CHECK(!fixed_alarm_due(a, 7, 0, today));       // silent this morning
    CHECK(fixed_alarm_due(a, 7, 0, tomorrow));     // rings tomorrow
    fixed_alarm_mark_fired(a, tomorrow);
    CHECK(!a.enabled && !fixed_alarm_due(a, 7, 0, alarm_day_key(2026, 12, 29)));

    /* "o data la 7" said at 06:59 still means "the next 7 o'clock" = today. */
    CHECK(fixed_alarm_pick_date(7, 0, 6, 59, today, tomorrow, false) == today);
    /* ... but said at/after 07:00 it moves to tomorrow. */
    CHECK(fixed_alarm_pick_date(7, 0, 7, 0, today, tomorrow, false) == tomorrow);
    CHECK(fixed_alarm_pick_date(7, 0, 7, 1, today, tomorrow, false) == tomorrow);
    CHECK(fixed_alarm_pick_date(6, 30, 6, 29, today, tomorrow, false) == today);
    /* Tomorrow is a calendar date: adding 86 400 s on the night the clocks go
       back (25 Oct 2026, EET) lands on the SAME date, which is how "maine" ended
       up targeting today. */
    {
        int y = 0, m = 0, d = 0;
        alarm_next_date(2026, 10, 25, &y, &m, &d);
        CHECK(y == 2026 && m == 10 && d == 26);          // the DST-change case
        alarm_next_date(2026, 10, 24, &y, &m, &d);
        CHECK(y == 2026 && m == 10 && d == 25);
        alarm_next_date(2026, 12, 31, &y, &m, &d);
        CHECK(y == 2027 && m == 1 && d == 1);            // year rollover
        alarm_next_date(2028, 2, 28, &y, &m, &d);
        CHECK(y == 2028 && m == 2 && d == 29);           // leap year
        alarm_next_date(2026, 2, 28, &y, &m, &d);
        CHECK(y == 2026 && m == 3 && d == 1);            // non-leap
        alarm_next_date(2000, 2, 28, &y, &m, &d);
        CHECK(y == 2000 && m == 2 && d == 29);           // 400-year rule
        alarm_next_date(2026, 4, 30, &y, &m, &d);
        CHECK(y == 2026 && m == 5 && d == 1);
        alarm_next_date(2026, 1, 31, &y, &m, &d);
        CHECK(y == 2026 && m == 2 && d == 1);
    }

    /* a daily alarm ignores the day field entirely */
    fixed_alarm_t daily{};
    daily.enabled = true; daily.daily = true; daily.hour = 7; daily.minute = 0;
    CHECK(fixed_alarm_due(daily, 7, 0, today));
    /* an alarm armed by an older firmware has no day (0) and keeps working */
    fixed_alarm_t legacy{};
    legacy.enabled = true; legacy.daily = false; legacy.hour = 7; legacy.minute = 0;
    CHECK(fixed_alarm_due(legacy, 7, 0, today));
}

static void test_alarm_restart() {
    int32_t d1 = alarm_day_key(2026, 12, 26);
    int32_t d2 = alarm_day_key(2026, 12, 27);

    /* Valid NVS values restore the alarm. */
    fixed_alarm_t a = fixed_alarm_from_nvs(1, 7, 30, 1, 0, 0);
    CHECK(a.enabled && a.daily && a.hour == 7 && a.minute == 30 && a.last_day == 0);
    CHECK(fixed_alarm_due(a, 7, 30, d1));

    /* Daily alarm fired today, rebooted, must not ring again today. */
    fixed_alarm_mark_fired(a, d1);
    fixed_alarm_t reloaded = fixed_alarm_from_nvs(a.enabled ? 1 : 0, a.hour, a.minute, a.daily ? 1 : 0, a.last_day, a.date_key);
    CHECK(reloaded.enabled && reloaded.daily && reloaded.last_day == d1);
    CHECK(!fixed_alarm_due(reloaded, 7, 30, d1));
    CHECK(fixed_alarm_due(reloaded, 7, 30, d2));

    /* One-shot alarm fired, rebooted (alarm_on=0 in NVS), stays off. */
    fixed_alarm_t b = fixed_alarm_from_nvs(1, 6, 15, 0, 0, 0);
    CHECK(b.enabled && !b.daily && fixed_alarm_due(b, 6, 15, d1));
    fixed_alarm_mark_fired(b, d1);
    CHECK(!b.enabled);
    reloaded = fixed_alarm_from_nvs(b.enabled ? 1 : 0, b.hour, b.minute, b.daily ? 1 : 0, b.last_day, b.date_key);
    CHECK(!reloaded.enabled && !fixed_alarm_due(reloaded, 6, 15, d2));

    /* A one-shot alarm's day survives the reboot; a corrupt day is dropped
       (alarm then behaves like the old "next time" one) instead of arming on a
       random date. */
    fixed_alarm_t dated = fixed_alarm_from_nvs(1, 7, 0, 0, 0, alarm_day_key(2026, 12, 28));
    CHECK(dated.enabled && !dated.daily && dated.date_key == alarm_day_key(2026, 12, 28));
    CHECK(!fixed_alarm_due(dated, 7, 0, alarm_day_key(2026, 12, 27)));
    CHECK(fixed_alarm_due(dated, 7, 0, alarm_day_key(2026, 12, 28)));
    fixed_alarm_t badDate = fixed_alarm_from_nvs(1, 7, 0, 0, 0, 12345);
    CHECK(badDate.enabled && badDate.date_key == 0);
    fixed_alarm_t dailyDate = fixed_alarm_from_nvs(1, 7, 0, 1, 0, alarm_day_key(2026, 12, 28));
    CHECK(dailyDate.daily && dailyDate.date_key == 0);   // daily has no single day

    /* Missing or corrupt values never arm an alarm. */
    CHECK(!fixed_alarm_from_nvs(0, 7, 30, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(2, 7, 30, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, -1, 30, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, 24, 30, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, 7, -1, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, 7, 60, 1, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, 7, 30, 2, 0, 0).enabled);
    CHECK(!fixed_alarm_from_nvs(1, 7, 30, 1, -1, 0).enabled);
}

static void test_weather_parse() {
    auto p = [](const char *s) { return assist_parse(s); };

    assist_cmd_t c = p("cum e vremea");
    CHECK(c.kind == ASSIST_WEATHER && !c.temp_only);
    CHECK(p("cum e vremea acum").kind == ASSIST_WEATHER);
    CHECK(p("ce zice meteo").kind == ASSIST_WEATHER);
    CHECK(p("cât e vremea afară").kind == ASSIST_WEATHER);
    c = p("ce temperatura e afara");
    CHECK(c.kind == ASSIST_WEATHER && c.temp_only);
    c = p("cât e temperatura afară");
    CHECK(c.kind == ASSIST_WEATHER && c.temp_only);
    CHECK(p("ce temperatura este afara").kind == ASSIST_WEATHER);
    CHECK(p("cat e temperatura de afara").kind == ASSIST_WEATHER);
    CHECK(p("care e temperatura afara").kind == ASSIST_WEATHER);
    CHECK(p("ce temperatura e la meteo").kind == ASSIST_WEATHER);

    /* SoC / room / water temperatures stay separate from outdoor weather. */
    CHECK(p("care e temperatura cipului").kind == ASSIST_NONE);
    CHECK(p("ce temperatura are cipul").kind == ASSIST_NONE);
    CHECK(p("temperatura interna").kind == ASSIST_NONE);
    CHECK(p("ce temperatura ai").kind == ASSIST_NONE);
    CHECK(p("care e temperatura camerei").kind == ASSIST_NONE);
    CHECK(p("ce temperatura e in camera").kind == ASSIST_NONE);
    CHECK(p("cat e temperatura apei").kind == ASSIST_NONE);
    CHECK(p("nu imi place vremea").kind == ASSIST_NONE);
    CHECK(p("cum functioneaza vremea").kind == ASSIST_NONE);
    CHECK(p("cum e vremea la Paris").kind == ASSIST_NONE);   /* city is set in panel */
    CHECK(p("").kind == ASSIST_NONE);
    CHECK(p("pune alarma la 7:30").kind == ASSIST_ALARM_SET);
}

static void test_weather_format() {
    weather_now_t w{};
    w.temp_c = 3.24f;
    w.feels_c = 0.5f;
    w.wind_kmh = 12.4f;
    w.code = 61;
    w.valid = true;

    std::string t = weather_format("Chisinau", w, true);
    CHECK(t.find("Chisinau") != std::string::npos);
    CHECK(t.find("3.2 C") != std::string::npos);
    CHECK(t.find("resimtire") != std::string::npos);
    std::string v = weather_format("Chisinau", w, false);
    CHECK(v.find("ploaie slaba") != std::string::npos);
    CHECK(v.find("12 km/h") != std::string::npos);
    std::string d = weather_format("Chisinau", w, false);
    CHECK(d.size() < 160);
    CHECK(std::string(weather_desc_ro(0)) == "senin");
    CHECK(std::string(weather_desc_ro(95)) == "furtuna");

    CHECK(weather_cache_fresh(1000, 1000 + 15 * 60 * 1000 - 1));
    CHECK(!weather_cache_fresh(1000, 1000 + 15 * 60 * 1000));
    CHECK(!weather_cache_fresh(0, 1000));
    CHECK(!weather_cache_fresh(2000, 1000));

    CHECK(weather_url_encode("Chisinau") == "Chisinau");
    CHECK(weather_url_encode("New York") == "New%20York");
}

int main() {
    test_alarm_parse();
    test_alarm_schedule();
    test_alarm_day();
    test_alarm_restart();
    test_weather_parse();
    test_weather_format();
    printf(fails ? "test_assist: %d FAILURES\n" : "test_assist: ALL OK\n", fails);
    return fails ? 1 : 0;
}
