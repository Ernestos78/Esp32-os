// SPDX-License-Identifier: GPL-3.0-or-later
#include "assist.h"
#include "textutil.h"
#include <string>
#include <vector>

static std::vector<std::string> split_words(const std::string &n) {
    std::vector<std::string> t;
    for (size_t i = 0; i < n.size();) {
        size_t j = n.find(' ', i);
        if (j == std::string::npos) j = n.size();
        if (j > i) t.push_back(n.substr(i, j - i));
        i = j + 1;
    }
    return t;
}

static bool has_token(const std::vector<std::string> &t, const char *w) {
    for (const auto &x : t) if (x == w) return true;
    return false;
}

static bool has_any_token(const std::vector<std::string> &t, std::initializer_list<const char *> words) {
    for (const char *w : words) if (has_token(t, w)) return true;
    return false;
}

static bool is_digits(const std::string &w) {
    if (w.empty() || w.size() > 4) return false;
    for (char c : w) if (c < '0' || c > '9') return false;
    return true;
}

static int digits_value(const std::string &w) {
    int v = 0;
    for (char c : w) v = v * 10 + (c - '0');
    return v;
}

static int num_word(const std::string &w) {
    static const struct { const char *w; int v; } W[] = {
        {"zero", 0}, {"unu", 1}, {"una", 1}, {"un", 1}, {"o", 1},
        {"doi", 2}, {"doua", 2}, {"trei", 3}, {"patru", 4}, {"cinci", 5},
        {"sase", 6}, {"sapte", 7}, {"opt", 8}, {"noua", 9}, {"zece", 10},
        {"unsprezece", 11}, {"doisprezece", 12}, {"treisprezece", 13},
        {"paisprezece", 14}, {"patrusprezece", 14}, {"cincisprezece", 15},
        {"saisprezece", 16}, {"saptesprezece", 17}, {"optsprezece", 18},
        {"nouasprezece", 19},
        {"douazeci", 20}, {"treizeci", 30}, {"patruzeci", 40}, {"cincizeci", 50},
        {"saizeci", 60}, {"saptezeci", 70}, {"optzeci", 80}, {"nouazeci", 90},
    };
    for (const auto &e : W) if (w == e.w) return e.v;
    return -1;
}

/* Parses digits, simple number words and Romanian compounds ("douazeci si cinci"). */
static bool parse_number_at(const std::vector<std::string> &t, size_t i, int *out, size_t *next) {
    if (i >= t.size()) return false;
    if (is_digits(t[i])) {
        *out = digits_value(t[i]);
        *next = i + 1;
        return true;
    }
    int w = num_word(t[i]);
    if (w < 0) return false;
    int total = w;
    size_t j = i + 1;
    if (w == 2 && j < t.size() && t[j] == "zeci") { total = 20; j++; }
    if (total >= 20 && total % 10 == 0 && j + 1 < t.size() && t[j] == "si") {
        int u = num_word(t[j + 1]);
        if (u >= 1 && u <= 9) { total += u; j += 2; }
    }
    *out = total;
    *next = j;
    return true;
}

static bool is_duration_unit(const std::string &w) {
    return w == "minut" || w == "minute" || w == "min" || w == "secund" || w == "secunde" ||
           w == "secunda" || w == "sec" || w == "ora" || w == "ore" || w == "ceas" || w == "ceasuri";
}

static bool token_has_digit(const std::string &w) {
    for (char c : w) if (c >= '0' && c <= '9') return true;
    return false;
}

/* "fara un sfert" / "fara sfert" is a clock phrase (minus 15 min), not a
   negation like "fara alarma". */
static bool fara_as_minus(const std::vector<std::string> &t, size_t i) {
    if (i >= t.size() || t[i] != "fara") return false;
    if (i + 1 < t.size() && t[i + 1] == "sfert") return true;
    if (i + 2 < t.size() && t[i + 1] == "un" && t[i + 2] == "sfert") return true;
    return false;
}

enum TimeParse { TIME_NO, TIME_OK, TIME_BAD };

/* Parse one clock time starting at token i: "7 30", "sapte si jumatate",
   "19:45", "7 seara", "7 fara un sfert". A trailing duration unit means a
   relative timer (TIME_NO). A clock-like value that is out of range or has
   trailing digits is TIME_BAD, so callers reject "25:00" / "7:3o" instead
   of falling through to the relative timer. */
static TimeParse parse_time_at(const std::vector<std::string> &t, size_t i, int *oh, int *om) {
    if (i >= t.size()) return TIME_NO;
    int hour = 0;
    size_t j = i;
    if (!parse_number_at(t, j, &hour, &j)) return TIME_NO;
    if (hour < 0 || hour > 23) return TIME_BAD;

    int minute = 0;
    bool minusQuarter = false;
    if (j < t.size() && t[j] == "si") {
        size_t k = j + 1;
        if (k < t.size() && (t[k] == "jumatate" || t[k] == "jumate")) {
            minute = 30; j = k + 1;
        } else if (k < t.size() && t[k] == "sfert") {
            minute = 15; j = k + 1;
        } else if (k + 1 < t.size() && t[k] == "un" && t[k + 1] == "sfert") {
            minute = 15; j = k + 2;
        } else {
            int v = 0;
            size_t nx = 0;
            if (!parse_number_at(t, k, &v, &nx)) return TIME_NO;
            if (v < 0 || v > 59) return TIME_BAD;
            minute = v;
            j = nx;
        }
    } else if (j < t.size() && (t[j] == "jumatate" || t[j] == "jumate")) {
        minute = 30; j++;
    } else if (j < t.size() && t[j] == "fara") {
        size_t k = j + 1;
        if (k < t.size() && t[k] == "un") k++;
        if (k >= t.size() || t[k] != "sfert") return TIME_NO;
        minusQuarter = true;
        minute = 45;
        j = k + 1;
    } else if (j < t.size() && is_digits(t[j])) {
        int v = 0;
        size_t nx = 0;
        if (!parse_number_at(t, j, &v, &nx)) return TIME_NO;
        if (v < 0 || v > 59) return TIME_BAD;
        minute = v;
        j = nx;
    } else if (j < t.size()) {
        int w = num_word(t[j]);
        if (w >= 20 && w % 10 == 0) {
            int v = 0;
            size_t nx = 0;
            if (!parse_number_at(t, j, &v, &nx)) return TIME_NO;
            if (v < 0 || v > 59) return TIME_BAD;
            minute = v;
            j = nx;
        } else if (token_has_digit(t[j])) {
            return TIME_BAD;   /* e.g. "7:3o" */
        }
    }

    /* "la 7 minute", "la 5 de minute", "la 7 si 30 de minute" are durations. */
    if (j < t.size()) {
        if (is_duration_unit(t[j])) return TIME_NO;
        if (t[j] == "de" && j + 1 < t.size() && is_duration_unit(t[j + 1])) return TIME_NO;
    }
    /* "7:30:99" / "7 30 45" / "7 30 si 15" are invalid clock values. */
    if (j < t.size()) {
        if (token_has_digit(t[j])) return TIME_BAD;
        if (t[j] == "si" && j + 1 < t.size() &&
            (token_has_digit(t[j + 1]) || num_word(t[j + 1]) >= 0)) return TIME_BAD;
    }

    if (minusQuarter) {
        if (hour == 0) return TIME_BAD;
        hour--;
    }

    bool pm = false, am = false, night = false;
    for (size_t k = 0; k < t.size(); k++) {
        if (t[k] == "seara") pm = true;
        else if (t[k] == "dimineata") am = true;
        else if (t[k] == "noaptea") night = true;
        else if (t[k] == "amiaza") {
            if (k > 0 && t[k - 1] == "dupa") pm = true;
            else if (hour < 12) pm = true;
        } else if (t[k] == "dupa" && k + 1 < t.size() && t[k + 1] == "amiaza") {
            pm = true;
        }
    }
    if (pm) {
        if (hour < 12) hour += 12;
        else if (hour == 12) hour = 0;   /* 12 seara = 00:00 */
    }
    if ((am || night) && hour == 12) hour = 0;

    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return TIME_BAD;
    *oh = hour;
    *om = minute;
    return TIME_OK;
}

static bool extract_clock_time(const std::vector<std::string> &t, int *h, int *m, bool *badTime) {
    if (badTime) *badTime = false;
    auto try_at = [&](size_t j) -> TimeParse {
        int th = 0, tm = 0;
        TimeParse r = parse_time_at(t, j, &th, &tm);
        if (r == TIME_OK) { *h = th; *m = tm; }
        return r;
    };
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == "la") {
            size_t j = i + 1;
            if (j < t.size() && (t[j] == "ora" || t[j] == "ore")) j++;
            TimeParse r = try_at(j);
            if (r == TIME_OK) return true;
            if (r == TIME_BAD) { if (badTime) *badTime = true; return false; }
        }
    }
    for (size_t i = 0; i < t.size(); i++) {
        if ((t[i] == "ora" || t[i] == "ore") && (i == 0 || (t[i - 1] != "la" && t[i - 1] != "peste"))) {
            TimeParse r = try_at(i + 1);
            if (r == TIME_OK) return true;
            if (r == TIME_BAD) { if (badTime) *badTime = true; return false; }
        }
    }
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == "alarma" || (t[i] == "ma" && i > 0 && t[i - 1] == "trezeste")) {
            size_t j = i + 1;
            if (j < t.size() && (t[j] == "la" || t[j] == "ora" || t[j] == "ore" || t[j] == "peste")) continue;
            TimeParse r = try_at(j);
            if (r == TIME_OK) return true;
            if (r == TIME_BAD) { if (badTime) *badTime = true; return false; }
        }
    }
    return false;
}

static bool has_question_word(const std::vector<std::string> &t, bool query) {
    if (has_any_token(t, {"cum", "pot", "poti", "stii", "exista", "functioneaza", "daca", "unde", "cine"}))
        return true;
    if (!query && has_any_token(t, {"ce", "cand", "cat"})) return true;
    for (size_t i = 0; i + 1 < t.size(); i++) {
        if (t[i] == "de" && t[i + 1] == "ce") return true;
    }
    return false;
}

static bool has_alarm_verb(const std::vector<std::string> &t) {
    return has_any_token(t, {"pune", "pun", "pui", "seteaza", "setez", "porneste", "pornesc",
                             "anuleaza", "anulez", "sterge", "sterg", "dezactiveaza", "scoate",
                             "opreste", "opresc", "trezeste", "fa", "programeaza", "programez"});
}

static bool match_exact(const std::vector<std::string> &t, std::initializer_list<const char *> p) {
    if (t.size() != p.size()) return false;
    size_t i = 0;
    for (const char *w : p) if (t[i++] != w) return false;
    return true;
}

static void trim_weather_fillers(std::vector<std::string> &t) {
    static const char *LEAD[] = {"imi", "spune", "zi", "mi", "te", "rog", "va", "arata"};
    static const char *TAIL[] = {"te", "rog", "acum", "repede", "putin", "va", "mai"};
    bool changed = true;
    while (changed && !t.empty()) {
        changed = false;
        for (const char *w : LEAD) {
            if (t.front() == w) { t.erase(t.begin()); changed = true; break; }
        }
    }
    changed = true;
    while (changed && !t.empty()) {
        changed = false;
        for (const char *w : TAIL) {
            if (t.back() == w) { t.pop_back(); changed = true; break; }
        }
    }
}

/* Strict weather phrasing: the city comes from the panel, so "cum e vremea la
   Paris" is not hijacked and answered with the configured city. */
static assist_cmd_t parse_weather(const std::vector<std::string> &raw) {
    assist_cmd_t out{};
    out.kind = ASSIST_NONE;
    if (raw.empty()) return out;
    if (has_any_token(raw, {"nu", "fara"})) return out;
    if (has_any_token(raw, {"cip", "cipului", "procesor", "procesorului", "placa", "placii",
                            "intern", "interna", "soc", "esp", "camera", "camerei", "apa", "apei",
                            "motor", "baterie", "bateriei"})) return out;

    std::vector<std::string> t = raw;
    trim_weather_fillers(t);
    if (t.empty()) return out;

    bool temp = false;
    bool ok = false;
    if (match_exact(t, {"ce", "temperatura", "e", "afara"}) ||
        match_exact(t, {"ce", "temperatura", "este", "afara"}) ||
        match_exact(t, {"cat", "e", "temperatura", "afara"}) ||
        match_exact(t, {"cat", "este", "temperatura", "afara"}) ||
        match_exact(t, {"cat", "e", "temperatura", "de", "afara"}) ||
        match_exact(t, {"cat", "este", "temperatura", "de", "afara"}) ||
        match_exact(t, {"care", "e", "temperatura", "afara"}) ||
        match_exact(t, {"care", "e", "temperatura", "de", "afara"}) ||
        match_exact(t, {"temperatura", "afara"}) ||
        match_exact(t, {"temperatura", "de", "afara"}) ||
        match_exact(t, {"ce", "temperatura", "avem", "afara"}) ||
        match_exact(t, {"ce", "temperatura", "e", "la", "meteo"}) ||
        match_exact(t, {"cat", "e", "temperatura", "la", "meteo"}) ||
        match_exact(t, {"cat", "este", "temperatura", "la", "meteo"}) ||
        match_exact(t, {"cat", "e", "de", "cald", "afara"}) ||
        match_exact(t, {"cat", "e", "de", "frig", "afara"})) {
        ok = true;
        temp = true;
    } else if (match_exact(t, {"cum", "e", "vremea"}) ||
               match_exact(t, {"cum", "este", "vremea"}) ||
               match_exact(t, {"cum", "e", "vremea", "afara"}) ||
               match_exact(t, {"cum", "este", "vremea", "afara"}) ||
               match_exact(t, {"cat", "e", "vremea"}) ||
               match_exact(t, {"cat", "este", "vremea"}) ||
               match_exact(t, {"cat", "e", "vremea", "afara"}) ||
               match_exact(t, {"cat", "este", "vremea", "afara"}) ||
               match_exact(t, {"ce", "e", "vremea"}) ||
               match_exact(t, {"ce", "este", "vremea"}) ||
               match_exact(t, {"ce", "vreme", "e"}) ||
               match_exact(t, {"ce", "vreme", "este"}) ||
               match_exact(t, {"ce", "vreme", "e", "afara"}) ||
               match_exact(t, {"vremea", "cum", "e"}) ||
               match_exact(t, {"vremea"}) ||
               match_exact(t, {"vremea", "afara"}) ||
               match_exact(t, {"ce", "zice", "vremea"}) ||
               match_exact(t, {"ce", "zice", "meteo"}) ||
               match_exact(t, {"cum", "e", "meteo"}) ||
               match_exact(t, {"cum", "este", "meteo"}) ||
               match_exact(t, {"meteo"})) {
        ok = true;
    }
    if (!ok) return out;
    out.kind = ASSIST_WEATHER;
    out.temp_only = temp;
    return out;
}

assist_cmd_t assist_parse(const char *msg) {
    assist_cmd_t out{};
    out.kind = ASSIST_NONE;
    out.daily = true;
    if (!msg || !msg[0]) return out;

    std::string n = norm_text(msg);
    if (n.empty()) return out;
    std::vector<std::string> t = split_words(n);
    bool negated = false;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == "nu" || t[i] == "nici") { negated = true; break; }
        if (t[i] == "fara" && !fara_as_minus(t, i)) { negated = true; break; }
    }

    /* ---- alarm query: "la cat e alarma", "cand suna alarma" ---- */
    if (!negated && !has_alarm_verb(t) && !has_question_word(t, true)) {
        bool query = has_words(n, "la cat e alarma") || has_words(n, "la cat este alarma") ||
                     has_words(n, "la ce ora e alarma") || has_words(n, "la ce ora este alarma") ||
                     has_words(n, "cat e alarma") || has_words(n, "cat este alarma") ||
                     has_words(n, "ce ora e alarma") || has_words(n, "cand e alarma") ||
                     has_words(n, "cand este alarma") || has_words(n, "cand suna alarma") ||
                     has_words(n, "alarma e pornita") || has_words(n, "alarma este pornita") ||
                     has_words(n, "e pornita alarma");
        if (query) { out.kind = ASSIST_ALARM_QUERY; return out; }
    }

    /* ---- alarm cancel / stop ringing ---- */
    if (!negated && !has_question_word(t, false)) {
        bool cancel = has_words(n, "anuleaza alarma") || has_words(n, "sterge alarma") ||
                      has_words(n, "dezactiveaza alarma") || has_words(n, "scoate alarma");
        if (cancel) { out.kind = ASSIST_ALARM_CANCEL; return out; }
        bool stop = has_words(n, "opreste alarma") || has_words(n, "stop alarma") ||
                    has_words(n, "termina alarma") || has_words(n, "inchide alarma");
        if (stop) { out.kind = ASSIST_ALARM_RING_STOP; return out; }
    }

    /* ---- alarm set: explicit request + a clock time ---- */
    if (!negated && !has_question_word(t, false)) {
        bool wantsAlarm = has_words(n, "pune alarma") || has_words(n, "pune o alarma") ||
                          has_words(n, "pune mi alarma") || has_words(n, "pune mi o alarma") ||
                          has_words(n, "pun alarma") || has_words(n, "seteaza alarma") ||
                          has_words(n, "seteaza o alarma") || has_words(n, "setez alarma") ||
                          has_words(n, "porneste alarma") || has_words(n, "porneste o alarma") ||
                          has_words(n, "programeaza alarma") || has_words(n, "fa alarma") ||
                          has_words(n, "fa o alarma") || has_words(n, "vreau alarma") ||
                          has_words(n, "vreau o alarma") || has_words(n, "trezeste ma");
        if (wantsAlarm) {
            int h = 0, m = 0;
            bool badTime = false;
            if (extract_clock_time(t, &h, &m, &badTime)) {
                bool daily = true;
                bool tomorrow = false;
                if (has_words(n, "o data") || has_words(n, "doar o data") ||
                    has_words(n, "o singura data") || has_words(n, "maine") ||
                    has_words(n, "doar maine")) daily = false;
                /* "maine" pins the DAY; "o data" only means "do not repeat", so
                   it may still ring later today. */
                if (has_words(n, "maine") || has_words(n, "doar maine")) tomorrow = true;
                if (has_words(n, "zilnic") || has_words(n, "in fiecare zi") ||
                    has_words(n, "in fiecare dimineata")) { daily = true; tomorrow = false; }
                out.kind = ASSIST_ALARM_SET;
                out.hour = (uint8_t)h;
                out.minute = (uint8_t)m;
                out.daily = daily;
                out.tomorrow = tomorrow && !daily;
                return out;
            }
            if (badTime) {
                out.kind = ASSIST_NONE;
                out.bad_time = true;
                return out;
            }
        }
    }

    /* ---- weather ---- */
    return parse_weather(t);
}

bool assist_ring_stop_phrase(const char *msg) {
    if (!msg) return false;
    std::string n = norm_text(msg);
    if (n.empty()) return false;
    if (has_words(n, "opreste alarma") || has_words(n, "stop alarma") ||
        has_words(n, "termina alarma") || has_words(n, "inchide alarma")) return true;
    return n == "gata" || n == "stop" || n == "opreste" || n == "termina" ||
           n == "ajunge" || n == "destul" || n == "gata gata";
}

int32_t alarm_day_key(int year, int month, int day) {
    return (int32_t)(year * 10000 + month * 100 + day);
}

void alarm_next_date(int year, int month, int day,
                     int *next_year, int *next_month, int *next_day) {
    static const int MDAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (!next_year || !next_month || !next_day) return;
    if (month < 1 || month > 12 || day < 1) {
        *next_year = year; *next_month = month; *next_day = day;
        return;
    }
    bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    int dim = MDAYS[month - 1] + ((month == 2 && leap) ? 1 : 0);
    int y = year, m = month, d = day + 1;
    if (d > dim) { d = 1; m++; }
    if (m > 12) { m = 1; y++; }
    *next_year = y; *next_month = m; *next_day = d;
}

int32_t fixed_alarm_pick_date(int hour, int minute, int now_hour, int now_minute,
                              int32_t today_key, int32_t tomorrow_key, bool force_tomorrow) {
    if (force_tomorrow) return tomorrow_key ? tomorrow_key : today_key;
    /* still ahead today? (equal minutes already passed) */
    bool ahead = (hour > now_hour) || (hour == now_hour && minute > now_minute);
    return (ahead || !tomorrow_key) ? today_key : tomorrow_key;
}

bool fixed_alarm_due(const fixed_alarm_t &alarm, int hour, int minute, int32_t day_key) {
    if (!alarm.enabled || alarm.hour != hour || alarm.minute != minute) return false;
    if (alarm.last_day == day_key) return false;      /* once per day at most */
    if (alarm.daily) return true;
    /* One-shot: only on its own day. date_key 0 = an alarm armed by an older
       firmware that stored no day; keep the old "next time this clock reads"
       behaviour for it instead of leaving it dead. */
    return alarm.date_key == 0 || alarm.date_key == day_key;
}

void fixed_alarm_mark_fired(fixed_alarm_t &alarm, int32_t day_key) {
    alarm.last_day = day_key;
    if (!alarm.daily) alarm.enabled = false;
}

fixed_alarm_t fixed_alarm_from_nvs(int32_t on, int32_t hour, int32_t minute,
                                   int32_t daily, int32_t last_day, int32_t date_key) {
    fixed_alarm_t a{};
    bool valid = on == 1 && hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59 &&
                 (daily == 0 || daily == 1) && last_day >= 0;
    /* A corrupt date key must never arm an alarm on a random day: keep only a
       plausible YYYYMMDD, otherwise fall back to the old "any day" behaviour. */
    if (date_key < 20000101 || date_key > 29991231) date_key = 0;
    if (!valid) return a;
    a.enabled = true;
    a.daily = daily != 0;
    a.hour = (uint8_t)hour;
    a.minute = (uint8_t)minute;
    a.last_day = last_day;
    a.date_key = (daily != 0) ? 0 : date_key;
    return a;
}
