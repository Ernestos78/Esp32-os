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

inline void trim_str(std::string &s) {
  while (!s.empty() && (unsigned char)s.front() <= ' ') s.erase(0, 1);
  while (!s.empty() && (unsigned char)s.back()  <= ' ') s.pop_back();
}

// Spoken duration -> seconds. "o ora si jumatate" = 5400 s (90 min), "jumate de ora" = 1800 s.
// Returns 0 when nothing numeric/recognisable was said, -1 when longer than 24 h.
inline int spoken_duration_sec(const std::string &n, int *outUnitSecs = nullptr, int *outValue = nullptr) {
  if (outUnitSecs) *outUnitSecs = 60;
  if (outValue)    *outValue = 0;

  int unit = 60;
  if (n.find("secund") != std::string::npos) unit = 1;
  else if ((n.find(" ora") != std::string::npos || n.find(" ore") != std::string::npos) &&
           n.find("minut") == std::string::npos) unit = 3600;

  bool half  = n.find("jumatate") != std::string::npos || n.find("jumate") != std::string::npos;
  bool quart = n.find("sfert") != std::string::npos;

  int v = 0;
  for (size_t i = 0; i < n.size(); i++) {
    if (n[i] >= '0' && n[i] <= '9') {
      while (i < n.size() && n[i] >= '0' && n[i] <= '9') v = v * 10 + (n[i++] - '0');
      break;
    }
  }
  if (v == 0) {
    static const struct { const char *w; int v; bool fraction; } W[] = {
      {" cincisprezece ", 15, false}, {" douazeci ", 20, false}, {" treizeci ", 30, false},
      {" patruzeci ", 40, false}, {" cincizeci ", 50, false}, {" saizeci ", 60, false},
      {" saisprezece ", 16, false}, {" saptesprezece ", 17, false}, {" optsprezece ", 18, false},
      {" nouasprezece ", 19, false}, {" unu ", 1, false}, {" una ", 1, false},
      {" zece ", 10, false}, {" noua ", 9, false}, {" opt ", 8, false}, {" sapte ", 7, false},
      {" sase ", 6, false}, {" cinci ", 5, false}, {" patru ", 4, false}, {" trei ", 3, false},
      {" doua ", 2, false}, {" doi ", 2, false}, {" un minut", 1, false},
      /* fractions carry no count: "un sfert de ora" is 900 s, not 3600+900 */
      {" un sfert", 0, true}, {" o jumatate", 0, true}, {" jumatate de", 0, true},
      {" o ora", 1, false}, {" o secunda", 1, false}, {" un ceas", 1, false}};
    std::string p = " " + n + " ";
    for (unsigned i = 0; i < sizeof W / sizeof W[0]; i++) {
      if (p.find(W[i].w) != std::string::npos) {
        if (W[i].fraction) { v = 0; half = half || W[i].w[2] == 'j'; }
        else v = W[i].v;
        break;
      }
    }
  }

  int64_t total;
  if (v <= 0) {
    if (!half && !quart) return 0;
    total = half ? unit / 2 : unit / 4;      // "jumate de ora" = 1800 s
  } else {
    total = (int64_t)v * unit;
    if (half)  total += unit / 2;            // "o ora si jumatate" = 5400 s
    if (quart) total += unit / 4;
  }
  if (total <= 0 || total > 24 * 3600) return -1;
  if (outUnitSecs) *outUnitSecs = unit;
  if (outValue)    *outValue = v;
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
