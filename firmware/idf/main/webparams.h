// SPDX-License-Identifier: GPL-3.0-or-later
// webparams.h — request-body decoding shared by the HTTP handlers.
//
// Pure C++ (no esp_http_server types) so the form/JSON parameter parsing can be
// fuzzed and unit-tested on the host: it is the code that turns a POST body into
// settings, so a wrong answer here writes the wrong value to NVS.
#pragma once
#include <string>
#include <map>
#include <cstdlib>
#include <cstdint>
#include <cerrno>
#include <cmath>

namespace webparams {

inline std::string urlDec(const std::string &s) {
  auto hexv = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o.push_back(' ');
    else if (s[i] == '%' && i + 2 < s.size() && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) {
      int v = (hexv(s[i + 1]) << 4) | hexv(s[i + 2]);
      if (v != 0) o.push_back((char)v);   /* %00 must not truncate a stored string */
      i += 2;
    } else o.push_back(s[i]);
  }
  return o;
}

inline std::map<std::string, std::string> parseForm(const std::string &body) {
  std::map<std::string, std::string> m;
  size_t i = 0;
  while (i < body.size()) {
    size_t amp = body.find('&', i);
    if (amp == std::string::npos) amp = body.size();
    std::string kv = body.substr(i, amp - i);
    size_t eq = kv.find('=');
    if (eq != std::string::npos) m[urlDec(kv.substr(0, eq))] = urlDec(kv.substr(eq + 1));
    i = amp + 1;
  }
  return m;
}

/* Start of the value for `"key":`. The key may appear escaped inside a string
   value ("spune \"text\": ..."), so only an unescaped occurrence followed by
   a colon counts. */
inline size_t jsonValuePos(const std::string &body, const char *key) {
  if (!key) return std::string::npos;
  const std::string needle = std::string("\"") + key + "\"";
  size_t from = 0;
  for (;;) {
    size_t pos = body.find(needle, from);
    if (pos == std::string::npos) return std::string::npos;
    size_t bs = 0, k = pos;
    while (k > 0 && body[k - 1] == '\\') { bs++; k--; }
    size_t q = pos + needle.size();
    while (q < body.size() && (body[q] == ' ' || body[q] == '\t' || body[q] == '\r' || body[q] == '\n')) q++;
    if ((bs & 1u) == 0 && q < body.size() && body[q] == ':') {
      q++;
      while (q < body.size() && (body[q] == ' ' || body[q] == '\t' || body[q] == '\r' || body[q] == '\n')) q++;
      return q;
    }
    from = pos + 1;
  }
}

inline std::string jsonGetStr(const std::string &body, const char *key) {
  size_t pos = jsonValuePos(body, key);
  if (pos == std::string::npos || pos >= body.size() || body[pos] != '"') return "";
  /* Reads 4 hex digits at body[at..at+3]; false if any is not a hex digit. */
  auto hex4 = [&](size_t at, unsigned &cp) -> bool {
    cp = 0;
    for (int i = 0; i < 4; i++) {
      if (at + (size_t)i >= body.size()) return false;
      char h = body[at + i];
      unsigned v;
      if (h >= '0' && h <= '9') v = (unsigned)(h - '0');
      else if (h >= 'a' && h <= 'f') v = (unsigned)(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') v = (unsigned)(h - 'A' + 10);
      else return false;
      cp = (cp << 4) | v;
    }
    return true;
  };
  pos++;
  std::string out;
  while (pos < body.size() && body[pos] != '"') {
    if (body[pos] == '\\' && pos + 1 < body.size()) {
      char e = body[++pos];
      /* Whitespace escapes collapse to a single space, as before; \b and \f used
         to leak through as the literal letters 'b' / 'f'. */
      if (e == 'n' || e == 'r' || e == 't' || e == 'b' || e == 'f') {
        out.push_back(' ');
      } else if (e == 'u' && pos + 4 < body.size()) {
        unsigned cp = 0;
        if (!hex4(pos + 1, cp)) {
          out.push_back('u');           /* not a valid escape: keep the literal */
        } else {
          pos += 4;
          if (cp >= 0xD800 && cp <= 0xDBFF && pos + 6 < body.size() &&
              body[pos + 1] == '\\' && body[pos + 2] == 'u') {
            unsigned lo = 0;
            if (hex4(pos + 3, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
              cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
              pos += 6;
            }
          }
          if (cp < 0x80) {
            out.push_back((char)cp);
          } else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
          } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
          } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
          }
        }
      } else {
        out.push_back(e);
      }
    } else {
      out.push_back(body[pos]);
    }
    pos++;
  }
  return out;
}

/* A JSON body (object/array) must never be parsed as a form: otherwise a string
   value like "x&mode=2" could spoof a parameter that was omitted/empty. */
inline bool bodyIsJson(const std::string &body) {
  size_t i = 0;
  while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) i++;
  return i < body.size() && (body[i] == '{' || body[i] == '[');
}

/* A JSON number has to end at a delimiter. "12.5" is not an integer setting:
   it used to be truncated to 12, so a fractional brightness moved the panel
   instead of leaving it alone. */
inline bool jsonNumberEnds(char c) {
  return c == '\0' || c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' ||
         c == '\r' || c == '\n';
}

/* Strict numeric conversion for parameter values: the WHOLE string must be a
   number, otherwise the caller's fallback is used. The loose strtol() form it
   replaced read "abc" as 0, so {"bright":"max"} silently set the panel to 0 %
   and {"mode":"eco"} silently selected mode 0. */
inline bool parseIntStrict(const std::string &s, long long *out) {
  if (!s.empty()) {
    errno = 0;
    char *end = nullptr;
    long long v = strtoll(s.c_str(), &end, 10);
    if (end && end != s.c_str() && *end == '\0' && errno != ERANGE) {
      *out = v;
      return true;
    }
  }
  return false;
}

inline bool parseFloatStrict(const std::string &s, float *out) {
  if (!s.empty()) {
    errno = 0;
    char *end = nullptr;
    float v = strtof(s.c_str(), &end);
    if (end && end != s.c_str() && *end == '\0' && errno != ERANGE && std::isfinite(v)) {
      *out = v;
      return true;
    }
  }
  return false;
}

inline std::string getParam(const std::string &body, const char *key) {
  std::string v = jsonGetStr(body, key);
  if (!v.empty()) return v;
  if (bodyIsJson(body)) return "";   /* JSON body: never fall back to form parsing */
  auto f = parseForm(body);
  return f.count(key) ? f[key] : "";
}

inline bool getBoolParam(const std::string &body, const char *key, bool fallback) {
  std::string s = jsonGetStr(body, key);
  if (!s.empty()) return (s == "1" || s == "true" || s == "on");
  size_t pos = jsonValuePos(body, key);
  if (pos != std::string::npos && pos < body.size()) {
    if (body.compare(pos, 4, "true") == 0) return true;
    if (body.compare(pos, 5, "false") == 0) return false;
    if (body[pos] == '1') return true;
    if (body[pos] == '0') return false;
  }
  if (bodyIsJson(body)) return fallback;
  auto f = parseForm(body);
  if (f.count(key)) return (f[key] == "1" || f[key] == "true" || f[key] == "on");
  return fallback;
}

inline int getIntParam(const std::string &body, const char *key, int fallback) {
  long long v = 0;
  std::string s = jsonGetStr(body, key);
  if (!s.empty()) return parseIntStrict(s, &v) ? (int)v : fallback;
  size_t pos = jsonValuePos(body, key);
  if (pos != std::string::npos && pos < body.size() &&
      (body[pos] == '-' || (body[pos] >= '0' && body[pos] <= '9'))) {
    /* bare JSON number: the digits must run straight into a delimiter, so
       {"bright":12.5} is rejected instead of becoming 12 */
    char *end = nullptr;
    long long n = strtoll(body.c_str() + pos, &end, 10);
    if (end && end != body.c_str() + pos && jsonNumberEnds(*end)) return (int)n;
    return fallback;
  }
  if (bodyIsJson(body)) return fallback;
  auto f = parseForm(body);
  if (f.count(key) && !f[key].empty()) return parseIntStrict(f[key], &v) ? (int)v : fallback;
  return fallback;
}

inline float getFloatParam(const std::string &body, const char *key, float fallback) {
  float v = 0.0f;
  std::string s = jsonGetStr(body, key);
  if (!s.empty()) return parseFloatStrict(s, &v) ? v : fallback;
  size_t pos = jsonValuePos(body, key);
  if (pos != std::string::npos && pos < body.size() &&
      (body[pos] == '-' || body[pos] == '.' || (body[pos] >= '0' && body[pos] <= '9'))) {
    char *end = nullptr;
    float f2 = strtof(body.c_str() + pos, &end);
    if (end && end != body.c_str() + pos && jsonNumberEnds(*end)) return f2;
    return fallback;
  }
  if (bodyIsJson(body)) return fallback;
  auto f = parseForm(body);
  if (f.count(key) && !f[key].empty()) return parseFloatStrict(f[key], &v) ? v : fallback;
  return fallback;
}

inline int64_t getInt64Param(const std::string &body, const char *key, int64_t fallback) {
  long long v = 0;
  std::string s = jsonGetStr(body, key);
  if (!s.empty()) return parseIntStrict(s, &v) ? (int64_t)v : fallback;
  size_t pos = jsonValuePos(body, key);
  if (pos != std::string::npos && pos < body.size() &&
      (body[pos] == '-' || (body[pos] >= '0' && body[pos] <= '9'))) {
    char *end = nullptr;
    long long n = strtoll(body.c_str() + pos, &end, 10);
    if (end && end != body.c_str() + pos && jsonNumberEnds(*end)) return (int64_t)n;
    return fallback;
  }
  if (bodyIsJson(body)) return fallback;
  auto f = parseForm(body);
  if (f.count(key) && !f[key].empty()) return parseIntStrict(f[key], &v) ? (int64_t)v : fallback;
  return fallback;
}


}  // namespace webparams
