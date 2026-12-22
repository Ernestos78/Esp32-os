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
    if (r) o.push_back(r);
    else if (c == 0xE2) o.push_back('-');
    i += extra;
  }
  return o;
}

inline std::vector<std::string> wrap_lines(const std::string &raw, size_t cols = 21) {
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
      if (!cur.empty()) out.push_back(cur);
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

// ---- word matching on norm_text() output (lowercase words separated by single spaces) ----
inline bool has_phrase(const std::string &n, const char *phrase) {       // whole words: "ce ora" does not match "ce oras"
  return (" " + n + " ").find(std::string(" ") + phrase + " ") != std::string::npos;
}
inline bool has_word_prefix(const std::string &n, const char *phrase) {  // "numara persoane" also matches "numara persoanele"
  return (" " + n).find(std::string(" ") + phrase) != std::string::npos;
}
inline bool starts_phrase(const std::string &n, const char *phrase) {    // the utterance begins with these words
  return (n + " ").rfind(std::string(phrase) + " ", 0) == 0;
}
inline int word_count(const std::string &n) {
  if (n.empty()) return 0;
  int c = 1;
  for (char ch : n) if (ch == ' ') c++;
  return c;
}

// ---- spoken durations (voice timer) ----
// words of a norm_text() string, with "30min" split into "30" "min"
inline std::vector<std::string> split_words(const std::string &n) {
  std::vector<std::string> w;
  std::string cur;
  for (char c : n) {
    bool cut = c == ' ' || (!cur.empty() && (cur.back() >= '0' && cur.back() <= '9') != (c >= '0' && c <= '9'));
    if (cut && !cur.empty()) { w.push_back(cur); cur.clear(); }
    if (c != ' ') cur.push_back(c);
  }
  if (!cur.empty()) w.push_back(cur);
  return w;
}
inline int duration_unit(const std::string &s) {
  if (s == "secunda" || s == "secunde" || s == "secunzi" || s == "sec") return 1;
  if (s == "minut" || s == "minute" || s == "minutul" || s == "min") return 60;
  if (s == "ora" || s == "ore" || s == "h") return 3600;
  return 0;
}
inline int ro_number(const std::string &s) {   // -1 = not a number word
  static const struct { const char *w; int v; } T[] = {
    {"un", 1}, {"o", 1}, {"unu", 1}, {"una", 1}, {"doi", 2}, {"doua", 2}, {"trei", 3}, {"patru", 4}, {"cinci", 5}, {"sase", 6},
    {"sapte", 7}, {"opt", 8}, {"noua", 9}, {"zece", 10}, {"unsprezece", 11}, {"unspe", 11}, {"doisprezece", 12}, {"douasprezece", 12},
    {"doispe", 12}, {"douaspe", 12}, {"treisprezece", 13}, {"treispe", 13}, {"paisprezece", 14}, {"paispe", 14}, {"cincisprezece", 15},
    {"cinsprezece", 15}, {"cinspe", 15}, {"cincispe", 15}, {"saisprezece", 16}, {"saispe", 16}, {"saptesprezece", 17}, {"saptespe", 17},
    {"optsprezece", 18}, {"optspe", 18}, {"nouasprezece", 19}, {"nouaspe", 19}, {"douazeci", 20}, {"treizeci", 30}, {"patruzeci", 40},
    {"cincizeci", 50}, {"saizeci", 60}, {"saptezeci", 70}, {"optzeci", 80}, {"nouazeci", 90}};
  for (const auto &e : T) if (s == e.w) return e.v;
  return -1;
}
// Duration in seconds: "10 minute", "o ora si jumatate", "douazeci si cinci de secunde", "1 ora si 30", "un sfert de ora".
// A number without a unit means minutes. Returns 0 when there is no duration.
inline long parse_duration_s(const std::string &n) {
  std::vector<std::string> w = split_words(n);
  auto at = [&](size_t i) -> std::string { return i < w.size() ? w[i] : std::string(); };
  long long total = 0, bare = -1;
  int lastUnit = 0;
  bool found = false;
  for (size_t i = 0; i < w.size();) {
    if (w[i] == "jumatate" || w[i] == "juma" || w[i] == "sfert") {
      size_t j = at(i + 1) == "de" ? i + 2 : i + 1;
      int u = duration_unit(at(j));
      int part = w[i] == "sfert" ? 4 : 2;
      if (u) { total += u / part; lastUnit = u; found = true; i = j + 1; continue; }
      if (lastUnit) { total += lastUnit / part; found = true; }                      // "o ora si jumatate" / "... si un sfert"
      else if (part == 2) { total += 30 * 60; found = true; }                        // "peste jumatate"
      i++;
      continue;
    }
    long long num = -1;
    size_t used = 1;
    if (w[i][0] >= '0' && w[i][0] <= '9') {
      num = 0;
      for (char c : w[i]) if (num < 1000000) num = num * 10 + (c - '0');
    } else {
      num = ro_number(w[i]);
      if (num >= 20 && at(i + 1) == "si") {                                          // "douazeci si cinci"
        int u = ro_number(at(i + 2));
        if (u >= 1 && u <= 9 && at(i + 2) != "o") { num += u; used = 3; }
      }
    }
    if (num < 0) { i++; continue; }
    size_t j = at(i + used) == "de" ? i + used + 1 : i + used;
    if (at(j) == "sferturi") {                                                       // "trei sferturi de ora"
      size_t k = at(j + 1) == "de" ? j + 2 : j + 1;
      int u = duration_unit(at(k));
      if (u) { total += num * (u / 4); lastUnit = u; found = true; i = k + 1; continue; }
    }
    int u = duration_unit(at(j));
    if (u) { total += num * u; lastUnit = u; found = true; i = j + 1; continue; }
    if (w[i] == "o" || w[i] == "un") { i++; continue; }                              // just an article ("un timer")
    if (lastUnit > 1 && i > 0 && w[i - 1] == "si") { lastUnit /= 60; total += num * lastUnit; found = true; }   // "o ora si 30"
    else if (bare < 0) bare = num;
    i += used;
  }
  if (!found) total = bare > 0 ? bare * 60 : 0;
  if (total > 1000000000) total = 1000000000;
  return (long)total;
}
// "alarma la ora 7" / "la 7" name a clock time (not supported); "la 5 minute" or "peste ..." name a duration.
inline bool is_clock_time(const std::string &n) {
  if (has_phrase(n, "peste")) return false;
  if (has_phrase(n, "la ora")) return true;
  std::vector<std::string> w = split_words(n);
  auto at = [&](size_t i) -> std::string { return i < w.size() ? w[i] : std::string(); };
  for (size_t i = 0; i + 1 < w.size(); i++) {
    bool digit = w[i + 1][0] >= '0' && w[i + 1][0] <= '9';
    if (w[i] != "la" || (!digit && ro_number(w[i + 1]) < 2)) continue;
    size_t j = i + 2;
    if (ro_number(w[i + 1]) >= 20 && at(j) == "si" && ro_number(at(j + 1)) >= 1) j += 2;
    if (at(j) == "de" || duration_unit(at(j))) continue;
    return true;
  }
  return false;
}
inline std::string format_duration(long s) {
  long h = s / 3600, m = (s % 3600) / 60, sec = s % 60;
  std::string o;
  if (h && !m && !sec) return std::to_string(h) + (h == 1 ? " ora" : " ore");
  if (h) o += std::to_string(h) + " h";
  if (m) o += (o.empty() ? "" : " ") + std::to_string(m) + " min";
  if (sec || o.empty()) o += (o.empty() ? "" : " ") + std::to_string(sec) + " sec";
  return o;
}

inline void trim_str(std::string &s) {
  while (!s.empty() && (unsigned char)s.front() <= ' ') s.erase(0, 1);
  while (!s.empty() && (unsigned char)s.back()  <= ' ') s.pop_back();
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
