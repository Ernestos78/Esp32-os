#pragma once
#include <string>
#include <vector>
#include <stdint.h>

inline std::string ascii_fold(const std::string &t) {
  std::string o;
  for (size_t i = 0; i < t.size(); i++) {
    uint8_t c = (uint8_t)t[i];
    uint8_t d = i + 1 < t.size() ? (uint8_t)t[i + 1] : 0;
    if (c < 0x80) { o.push_back((char)c); continue; }
    char r = 0;
    if      (c == 0xC4 && d == 0x83) r = 'a';
    else if (c == 0xC4 && d == 0x82) r = 'A';
    else if (c == 0xC3 && d == 0xA2) r = 'a';
    else if (c == 0xC3 && d == 0x82) r = 'A';
    else if (c == 0xC3 && d == 0xAE) r = 'i';
    else if (c == 0xC3 && d == 0x8E) r = 'I';
    else if ((c == 0xC8 && d == 0x99) || (c == 0xC5 && d == 0x9F)) r = 's';
    else if ((c == 0xC8 && d == 0x98) || (c == 0xC5 && d == 0x9E)) r = 'S';
    else if ((c == 0xC8 && d == 0x9B) || (c == 0xC5 && d == 0xA3)) r = 't';
    else if ((c == 0xC8 && d == 0x9A) || (c == 0xC5 && d == 0xA2)) r = 'T';
    size_t extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    /* Never consume an ASCII byte as a continuation: a truncated/invalid
       sequence used to swallow the character after it. */
    for (size_t k = 1; k <= extra; k++) {
      if (i + k >= t.size() || ((uint8_t)t[i + k] & 0xC0) != 0x80) { extra = k - 1; break; }
    }
    if (r) o.push_back(r);
    else if (c == 0xE2 && extra == 2) {
      /* 0xE2 0x80 xx punctuation: map the common ones to ASCII, drop the rest.
         Emitting '-' for every 0xE2 sequence turned quotes, ellipses and the
         euro sign into a dash. */
      uint8_t e1 = (uint8_t)t[i + 1], e2 = (uint8_t)t[i + 2];
      if (e1 == 0x80 && (e2 == 0x93 || e2 == 0x94 || e2 == 0x95)) o.push_back('-');   // en/em dash, bullet
      else if (e1 == 0x80 && (e2 == 0x98 || e2 == 0x99)) o.push_back('\'');           // curly single quotes
      else if (e1 == 0x80 && (e2 == 0x9C || e2 == 0x9D)) o.push_back('"');            // curly double quotes
      else if (e1 == 0x80 && e2 == 0xA6) o.push_back('.');                           // ellipsis
    }
    i += extra;
  }
  return o;
}

inline std::vector<std::string> wrap_lines(const std::string &raw, size_t cols = 21) {
  if (cols == 0) cols = 1;
  std::string t = ascii_fold(raw);
  std::vector<std::string> out;
  std::string cur;
  size_t i = 0;
  while (i < t.size() && out.size() < 24) {
    size_t sp = t.find(' ', i);
    if (sp == std::string::npos) sp = t.size();
    std::string w = t.substr(i, sp - i);
    while (w.size() > cols) {
      if (!cur.empty()) { out.push_back(cur); cur.clear(); }
      if (out.size() >= 24) break;
      out.push_back(w.substr(0, cols));
      w = w.substr(cols);
    }
    if (cur.size() + w.size() + (cur.empty() ? 0 : 1) > cols) {
      if (!cur.empty() && out.size() < 24) out.push_back(cur);
      cur = w;
    } else {
      if (!cur.empty()) cur.push_back(' ');
      cur += w;
    }
    i = sp + 1;
  }
  if (!cur.empty() && out.size() < 24) out.push_back(cur);
  return out;
}

inline std::string norm_text(const std::string &s) {
  std::string a = ascii_fold(s), o;
  for (char ch : a) {
    unsigned char u = (unsigned char)ch;
    if (u >= 'A' && u <= 'Z') o.push_back((char)(u + 32));
    else if ((u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')) o.push_back((char)u);
    else if (!o.empty() && o.back() != ' ') o.push_back(' ');
  }
  while (!o.empty() && o.back() == ' ') o.pop_back();
  return o;
}

// Whole-word match on norm_text() output: "ce ora" must not match "ce oras".
inline bool has_words(const std::string &n, const char *phrase) {
  return (" " + n + " ").find(std::string(" ") + phrase + " ") != std::string::npos;
}

// "noapte buna" is an order; "de ce adormim" or "cum se spune noapte buna" are questions.
inline bool is_sleep_request(const std::string &n) {
  size_t words = n.empty() ? 0 : 1;
  for (char c : n) if (c == ' ') words++;
  return words <= 4 && !has_words(n, "nu") && !has_words(n, "cum") && !has_words(n, "ce") && !has_words(n, "adormim");
}

inline void trim_str(std::string &s) {
  while (!s.empty() && (unsigned char)s.front() <= ' ') s.erase(0, 1);
  while (!s.empty() && (unsigned char)s.back()  <= ' ') s.pop_back();
}

// Spoken duration -> seconds. "o ora si jumatate" = 5400 s (90 min), "jumate de ora" = 1800 s,
// "un ceas" = 3600 s, "o ora si 30 de minute" = 5400 s.
// Returns 0 when nothing numeric/recognisable was said, -1 when longer than 24 h.
inline int spoken_duration_sec(const std::string &n, int *outUnitSecs = nullptr, int *outValue = nullptr) {
  if (outUnitSecs) *outUnitSecs = 60;
  if (outValue)    *outValue = 0;

  bool half  = n.find("jumatate") != std::string::npos || n.find("jumate") != std::string::npos;
  bool quart = n.find("sfert") != std::string::npos;

  std::vector<std::string> t;
  for (size_t i = 0; i < n.size();) {
    size_t j = n.find(' ', i);
    if (j == std::string::npos) j = n.size();
    if (j > i) t.push_back(n.substr(i, j - i));
    i = j + 1;
  }

  auto num = [](const std::string &w) -> int {
    if (w.empty() || w.size() > 16) return -1;
    bool dig = true;
    int v = 0;
    for (char c : w) {
      if (c < '0' || c > '9') { dig = false; break; }
      int d = c - '0';
      if (v > (INT32_MAX - d) / 10) return -1;   /* absurd number: not a duration */
      v = v * 10 + d;
    }
    if (dig) return v;
    static const struct { const char *w; int v; } W[] = {
      {"unsprezece", 11}, {"doisprezece", 12}, {"treisprezece", 13}, {"paisprezece", 14},
      {"patrusprezece", 14}, {"cincisprezece", 15}, {"saisprezece", 16}, {"saptesprezece", 17},
      {"optsprezece", 18}, {"nouasprezece", 19},
      {"douazeci", 20}, {"treizeci", 30}, {"patruzeci", 40}, {"cincizeci", 50},
      {"saizeci", 60}, {"saptezeci", 70}, {"optzeci", 80}, {"nouazeci", 90},
      {"unu", 1}, {"una", 1}, {"doi", 2}, {"doua", 2}, {"trei", 3}, {"patru", 4}, {"cinci", 5},
      {"sase", 6}, {"sapte", 7}, {"opt", 8}, {"noua", 9}, {"zece", 10}, {"o", 1}, {"un", 1}};
    for (const auto &e : W) if (w == e.w) return e.v;
    return -1;
  };
  /* Parse a Romanian count ending at idx. "douazeci si cinci" is 25, not 5:
     scanning backwards joins a tens word with the unit that follows it. */
  auto count_before = [&](size_t idx, bool *found) -> int {
    *found = false;
    int total = 0;
    int parts = 0;
    for (int k = (int)idx - 1; k >= 0 && k >= (int)idx - 4; --k) {
      const std::string &w = t[(size_t)k];
      if (w == "sfert" || w == "jumatate" || w == "jumate") break;  /* fraction, not a count */
      if (w == "de" || w == "si") continue;
      int v = num(w);
      if (v < 0) break;
      if (parts == 0) { total = v; parts = 1; }
      else if (v >= 20 && v % 10 == 0 && total > 0 && total < 10) { total += v; parts++; }
      else break;
    }
    *found = parts > 0;
    return total;
  };
  /* Forward version used for a bare number ("pune douazeci si cinci"). */
  auto count_at = [&](size_t idx, int *out) -> bool {
    int total = 0;
    bool got = false;
    for (size_t k = idx; k < t.size(); k++) {
      if (t[k] == "de" || t[k] == "si") continue;
      int v = num(t[k]);
      if (v < 0) break;
      if (!got) { total = v; got = true; }
      else if (v >= 20 && v % 10 == 0 && total > 0 && total < 10) { total += v; }
      else if (total >= 20 && total % 10 == 0 && total < 100 && v > 0 && v < 10) { total += v; }
      else break;
    }
    if (out) *out = total;
    return got;
  };
  auto is_hour = [](const std::string &w) { return w == "ora" || w == "ore" || w == "ceas" || w == "ceasuri"; };
  auto is_min  = [](const std::string &w) { return w == "minut" || w == "minute"; };
  auto is_sec  = [](const std::string &w) { return w == "secund" || w == "secunde" || w == "secunda"; };

  int h = 0, m = 0, s = 0, bare = -1, lastUnit = 60;
  bool anyCount = false;
  size_t lastUnitPos = SIZE_MAX;      /* token index of the last unit word */
  for (size_t i = 0; i < t.size(); i++) {
    bool f = false;
    if (is_hour(t[i])) { int v = count_before(i, &f); if (f) { h = v; anyCount = true; } lastUnit = 3600; lastUnitPos = i; }
    else if (is_min(t[i])) { int v = count_before(i, &f); if (f) { m = v; anyCount = true; } lastUnit = 60; lastUnitPos = i; }
    else if (is_sec(t[i])) { int v = count_before(i, &f); if (f) { s = v; anyCount = true; } lastUnit = 1; lastUnitPos = i; }
    /* a bare number may not start at a filler ("de"/"si" would reach a following
       article and read "... si un cronometru" as 1 minute), and the count in
       "trei sferturi" belongs to the fraction */
    else if (bare < 0 && t[i] != "o" && t[i] != "un" && t[i] != "de" && t[i] != "si" &&
             !(i + 1 < t.size() && t[i + 1] == "sferturi")) {
      int v = 0;
      if (count_at(i, &v)) bare = v;
    }
  }
  /* "pune 1 ora 30" / "pune 5 minute 30": a bare number spoken AFTER the last
     unit belongs to the next smaller unit (hours -> minutes, minutes ->
     seconds). It used to be dropped, so "1 ora 30" armed a 1-hour timer. */
  if (lastUnitPos != SIZE_MAX && anyCount) {
    for (size_t k = lastUnitPos + 1; k < t.size(); k++) {
      if (t[k] == "si" || t[k] == "de") continue;
      int v = num(t[k]);
      if (v < 0) break;                    /* next word is not a number */
      /* "un sfert" / "trei sferturi" / "jumatate" is a FRACTION of the unit,
         not a count of the next unit: never read it as minutes/seconds. */
      if (k + 1 < t.size() &&
          (t[k + 1] == "sfert" || t[k + 1] == "sferturi" ||
           t[k + 1] == "jumatate" || t[k + 1] == "jumate")) break;
      if (v <= 59) {
        if (lastUnit == 3600 && m == 0) m = v;
        else if (lastUnit == 60 && s == 0) s = v;
      }
      break;
    }
  }

  int quarters = 1;                          /* "trei sferturi" = 3 x 1/4 */
  bool unitSaid = false;
  int halfUnit = 0, quartUnit = 0;
  for (size_t i = 0; i < t.size(); i++) {
    if (is_hour(t[i]) || is_min(t[i]) || is_sec(t[i])) unitSaid = true;
    if (t[i] == "sferturi") {
      bool f = false;
      int v = count_before(i, &f);
      if (f && v >= 1 && v <= 3) quarters = v;
    }
  }
  /* A fraction belongs to the unit NEAREST to it, not the last unit in the
     sentence: "trei sferturi de ora si 5 minute" is 45 min + 5 min, but reading
     the last unit ("minute") turned the three quarters into 45 seconds. */
  auto nearest_unit = [&](size_t fi) -> int {
    int best = 0, bestd = 1 << 30;
    for (size_t k = 0; k < t.size(); k++) {
      int u = is_hour(t[k]) ? 3600 : is_min(t[k]) ? 60 : is_sec(t[k]) ? 1 : 0;
      if (!u) continue;
      int d = (int)k > (int)fi ? (int)k - (int)fi : (int)fi - (int)k;
      if (d < bestd) { bestd = d; best = u; }
    }
    return best;
  };
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] == "jumatate" || t[i] == "jumate") { int u = nearest_unit(i); if (u) halfUnit = u; }
    else if (t[i] == "sfert" || t[i] == "sferturi") { int u = nearest_unit(i); if (u) quartUnit = u; }
  }
  /* "un sfert" / "o jumatate" with no unit word means of an hour */
  if (!unitSaid && bare < 0) lastUnit = 3600;

  if (!anyCount) {
    if (bare < 0) {
      if (!half && !quart) return 0;         /* "o ora"/"ora" alone or plain chatter */
    } else {
      m = bare;                              /* a bare number means minutes ("pune 5") */
    }
  }

  int64_t total = (int64_t)h * 3600 + (int64_t)m * 60 + s;
  if (half)  total += (halfUnit  ? halfUnit  : lastUnit) / 2;         /* half of the nearest unit */
  if (quart) total += (int64_t)quarters * ((quartUnit ? quartUnit : lastUnit) / 4);
  if (total <= 0) return 0;
  if (total > 24 * 3600) return -1;
  if (outUnitSecs) *outUnitSecs = lastUnit;
  if (outValue)    *outValue = h ? h : (m ? m : s);
  return (int)total;
}

inline void parse_mood_reply(const std::string &raw, std::string &mood, std::string &text) {
  text = raw;
  trim_str(text);
  mood = "neutral";
  if (!text.empty() && text[0] == '[') {
    size_t e = text.find(']');
    if (e != std::string::npos && e > 1 && e < 14) {
      std::string tag = norm_text(text.substr(1, e - 1));
      if (tag == "happy" || tag == "sad" || tag == "think" || tag == "neutral" ||
          tag == "angry" || tag == "sleepy" || tag == "love" || tag == "surprised" ||
          tag == "wink" || tag == "cool" || tag == "dizzy" || tag == "shy" ||
          tag == "excited" || tag == "party" || tag == "cyber") {
        mood = tag;
      }
      text = text.substr(e + 1);
      trim_str(text);
    }
  }
}
