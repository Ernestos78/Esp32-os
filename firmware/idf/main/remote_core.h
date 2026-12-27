// SPDX-License-Identifier: GPL-3.0-or-later
// remote_core.h — pure logic for remote control over MQTT (host-tested).
//
// No ESP-IDF dependency: the firmware wraps this with esp-mqtt (remote.cpp),
// and tests/test_remote.cpp compiles the real rules on the PC. It holds:
//   - broker host / user / password / device id validation,
//   - per-device topic names (deskbot/<deviceId>/cmd|state|resp),
//   - a strict, small JSON parser for flat command objects,
//   - the command schema (allowlist of 6 commands, size and time limits),
//   - duplicate-id ring, token-bucket rate limiter, ack/state JSON writers,
//   - the read-only rule for remote chat (time only, never local actions).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "textutil.h"

namespace remote {

// ---- limits (shared with the docs/ PWA; keep the two sides identical) ----
static const size_t kMaxMsgBytes   = 384;   // raw MQTT payload limit
static const size_t kMaxTextBytes  = 200;   // say / chat text limit (UTF-8 bytes)
static const size_t kMaxReplyBytes = 240;   // reply text sent back on /resp
static const size_t kMaxIdBytes    = 32;    // command id (dedupe key)
static const size_t kMaxDeviceId   = 24;
static const size_t kMinDeviceId   = 3;
static const size_t kMaxHostBytes  = 96;
static const size_t kMaxUserBytes  = 64;
static const size_t kMaxPassBytes  = 128;
static const long long kMaxSkewSec = 60;    // drop commands older (or further ahead) than 60 s
static const int    kPort          = 8883;  // MQTT over TLS only
static const int    kAnimCount     = 22;
static const size_t kDedupeSlots   = 16;

static const char *const kMoods[] = {
  "neutral", "happy", "sad", "think", "angry", "sleepy", "love", "surprised", "wink",
  "cool", "dizzy", "shy", "excited", "party", "cyber"
};
static const int kMoodCount = (int)(sizeof(kMoods) / sizeof(kMoods[0]));

inline bool moodValid(const char *m) {
  if (!m) return false;
  for (int i = 0; i < kMoodCount; i++) if (strcmp(m, kMoods[i]) == 0) return true;
  return false;
}

inline bool asciiAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// ---- validation ------------------------------------------------------------
inline bool validHost(const char *h) {
  if (!h) return false;
  size_t n = strlen(h);
  if (n < 4 || n > kMaxHostBytes) return false;
  if (h[0] == '.' || h[n - 1] == '.') return false;
  size_t label = 0;
  for (size_t i = 0; i < n; i++) {
    char c = h[i];
    if (c == '.') {
      if (label == 0) return false;
      label = 0;
      continue;
    }
    if (c == '-') {
      if (label == 0) return false;                       // leading hyphen
      if (i + 1 < n && (h[i + 1] == '.' || h[i + 1] == '-')) return false;
    } else if (!asciiAlnum(c)) {
      return false;                                       // scheme, slash, space, #, +, ...
    }
    if (++label > 63) return false;
  }
  return label > 0;
}

inline bool validDeviceId(const char *id) {
  if (!id) return false;
  size_t n = strlen(id);
  if (n < kMinDeviceId || n > kMaxDeviceId) return false;
  for (size_t i = 0; i < n; i++) {
    char c = id[i];
    bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    if (!alnum && c != '-') return false;
    if (c == '-' && (i == 0 || i == n - 1)) return false;
  }
  return true;
}

inline bool validUser(const char *u) {
  if (!u) return false;
  size_t n = strlen(u);
  if (n < 1 || n > kMaxUserBytes) return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)u[i];
    if (c < 0x20 || c == 0x7f) return false;
  }
  return true;
}

inline bool validPass(const char *p) {
  if (!p) return false;
  size_t n = strlen(p);
  if (n < 1 || n > kMaxPassBytes) return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 0x20 || c == 0x7f) return false;
  }
  return true;
}

inline bool validCmdId(const char *s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n < 1 || n > kMaxIdBytes) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (!(asciiAlnum(c) || c == '_' || c == '-')) return false;
  }
  return true;
}

enum class CfgErr {
  Ok = 0,
  HostRequired, HostInvalid,
  UserRequired, UserInvalid,
  PassRequired, PassInvalid,
  DeviceInvalid,
};

// Empty fields are allowed while the feature is disabled (settings can be
// cleared). Enabling needs host + user + password; an empty device id means
// "use the default (deskbot-<mac>)".
inline CfgErr validateConfig(bool enabled, const char *host, const char *user, bool hasPass, const char *device) {
  bool hostEmpty = !host || !host[0];
  if (hostEmpty) { if (enabled) return CfgErr::HostRequired; }
  else if (!validHost(host)) return CfgErr::HostInvalid;
  bool userEmpty = !user || !user[0];
  if (userEmpty) { if (enabled) return CfgErr::UserRequired; }
  else if (!validUser(user)) return CfgErr::UserInvalid;
  if (!hasPass) { if (enabled) return CfgErr::PassRequired; }
  if (device && device[0] && !validDeviceId(device)) return CfgErr::DeviceInvalid;
  return CfgErr::Ok;
}

inline const char *cfgErrCode(CfgErr e) {
  switch (e) {
    case CfgErr::Ok: return "";
    case CfgErr::HostRequired: return "host required";
    case CfgErr::HostInvalid: return "host invalid";
    case CfgErr::UserRequired: return "user required";
    case CfgErr::UserInvalid: return "user invalid";
    case CfgErr::PassRequired: return "password required";
    case CfgErr::PassInvalid: return "password invalid";
    case CfgErr::DeviceInvalid: return "device id invalid";
  }
  return "config invalid";
}

// ---- topics ----------------------------------------------------------------
struct Topics {
  char cmd[64];
  char state[64];
  char resp[64];
};

inline bool buildTopics(const char *deviceId, Topics &out) {
  memset(&out, 0, sizeof(out));
  if (!validDeviceId(deviceId)) return false;
  snprintf(out.cmd, sizeof(out.cmd), "deskbot/%s/cmd", deviceId);
  snprintf(out.state, sizeof(out.state), "deskbot/%s/state", deviceId);
  snprintf(out.resp, sizeof(out.resp), "deskbot/%s/resp", deviceId);
  return true;
}

// ---- strict flat JSON (objects with string/int/bool values only) ----------
enum class JsonErr { Ok = 0, TooBig, Syntax, TooManyKeys, ValueTooLong, DuplicateKey };
enum class JType { Invalid = 0, String, Int, Bool };

struct JVal {
  JType type;
  char str[kMaxTextBytes + 1];
  size_t len;
  long long num;
  bool b;
};

struct JField {
  char key[16];
  JVal v;
};

struct JMsg {
  JField f[8];
  int n;
};

namespace detail {

inline bool isWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

inline int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline bool appendByte(char *out, size_t cap, size_t &n, char c) {
  if (n + 1 >= cap) return false;
  out[n++] = c;
  return true;
}

// Parses a JSON string starting after the opening quote. NUL is rejected so
// the decoded value is always a plain C string.
inline JsonErr parseString(const char *data, size_t len, size_t &i, char *out, size_t cap, size_t *outLen) {
  size_t n = 0;
  while (i < len) {
    unsigned char c = (unsigned char)data[i++];
    if (c == '"') {
      out[n] = '\0';
      if (outLen) *outLen = n;
      return JsonErr::Ok;
    }
    if (c < 0x20) return JsonErr::Syntax;                 // raw control char
    if (c != '\\') {
      if (!appendByte(out, cap, n, (char)c)) return JsonErr::ValueTooLong;
      continue;
    }
    if (i >= len) return JsonErr::Syntax;
    char e = data[i++];
    if (e == '"' || e == '\\' || e == '/') {
      if (!appendByte(out, cap, n, e)) return JsonErr::ValueTooLong;
    } else if (e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
      char v = e == 'b' ? '\b' : e == 'f' ? '\f' : e == 'n' ? '\n' : e == 'r' ? '\r' : '\t';
      if (!appendByte(out, cap, n, v)) return JsonErr::ValueTooLong;
    } else if (e == 'u') {
      if (i + 4 > len) return JsonErr::Syntax;
      unsigned cp = 0;
      for (int k = 0; k < 4; k++) {
        int h = hexVal(data[i + k]);
        if (h < 0) return JsonErr::Syntax;
        cp = (cp << 4) | (unsigned)h;
      }
      i += 4;
      if (cp == 0) return JsonErr::Syntax;                // embedded NUL
      if (cp >= 0xD800 && cp <= 0xDBFF) {
        if (i + 6 > len || data[i] != '\\' || data[i + 1] != 'u') return JsonErr::Syntax;
        unsigned lo = 0;
        for (int k = 0; k < 4; k++) {
          int h = hexVal(data[i + 2 + k]);
          if (h < 0) return JsonErr::Syntax;
          lo = (lo << 4) | (unsigned)h;
        }
        if (lo < 0xDC00 || lo > 0xDFFF) return JsonErr::Syntax;
        cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
        i += 6;
      } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
        return JsonErr::Syntax;                           // lone low surrogate
      }
      char tmp[4];
      size_t tl = 0;
      if (cp < 0x80) {
        tmp[tl++] = (char)cp;
      } else if (cp < 0x800) {
        tmp[tl++] = (char)(0xC0 | (cp >> 6));
        tmp[tl++] = (char)(0x80 | (cp & 0x3F));
      } else if (cp < 0x10000) {
        tmp[tl++] = (char)(0xE0 | (cp >> 12));
        tmp[tl++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[tl++] = (char)(0x80 | (cp & 0x3F));
      } else {
        tmp[tl++] = (char)(0xF0 | (cp >> 18));
        tmp[tl++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[tl++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[tl++] = (char)(0x80 | (cp & 0x3F));
      }
      if (n + tl >= cap) return JsonErr::ValueTooLong;
      memcpy(out + n, tmp, tl);
      n += tl;
    } else {
      return JsonErr::Syntax;
    }
  }
  return JsonErr::Syntax;
}

inline JsonErr parseInteger(const char *data, size_t len, size_t &i, long long &out) {
  bool neg = false;
  if (i < len && data[i] == '-') {
    neg = true;
    i++;
    if (i >= len) return JsonErr::Syntax;
  }
  if (data[i] == '0') {
    i++;
    if (i < len && data[i] >= '0' && data[i] <= '9') return JsonErr::Syntax;   // leading zero
  } else if (data[i] >= '1' && data[i] <= '9') {
    while (i < len && data[i] >= '0' && data[i] <= '9') i++;
  } else {
    return JsonErr::Syntax;
  }
  if (i < len && (data[i] == '.' || data[i] == 'e' || data[i] == 'E')) return JsonErr::Syntax;
  // Digits ended; accumulate (bounded to 2^53-1 so a JS number always round-trips).
  const long long kMax = 9007199254740991LL;
  long long v = 0;
  size_t k = i;
  while (k > 0) {
    char c = data[k - 1];
    if (c < '0' || c > '9') break;
    k--;
  }
  for (; k < i; k++) {
    int d = data[k] - '0';
    if (v > (kMax - d) / 10) return JsonErr::Syntax;
    v = v * 10 + d;
  }
  out = neg ? -v : v;
  return JsonErr::Ok;
}

}  // namespace detail

inline JsonErr parseJson(const char *data, size_t len, JMsg &out) {
  memset(&out, 0, sizeof(out));
  if (!data || len == 0) return JsonErr::Syntax;
  if (len > kMaxMsgBytes) return JsonErr::TooBig;
  size_t i = 0;
  while (i < len && detail::isWs(data[i])) i++;
  if (i >= len || data[i] != '{') return JsonErr::Syntax;
  i++;
  while (i < len && detail::isWs(data[i])) i++;
  if (i < len && data[i] == '}') {
    i++;
    while (i < len && detail::isWs(data[i])) i++;
    return i == len ? JsonErr::Ok : JsonErr::Syntax;
  }
  for (;;) {
    if (out.n >= (int)(sizeof(out.f) / sizeof(out.f[0]))) return JsonErr::TooManyKeys;
    while (i < len && detail::isWs(data[i])) i++;
    if (i >= len || data[i] != '"') return JsonErr::Syntax;
    i++;
    JField &f = out.f[out.n];
    memset(&f, 0, sizeof(f));
    size_t kl = 0;
    while (i < len && data[i] != '"') {
      char c = data[i++];
      bool okc = (c >= 'a' && c <= 'z') || c == '_' || (c >= '0' && c <= '9');
      if (!okc || kl + 1 >= sizeof(f.key)) return JsonErr::Syntax;
      f.key[kl++] = c;
    }
    if (i >= len || kl == 0) return JsonErr::Syntax;
    i++;                                                  // closing quote
    for (int k = 0; k < out.n; k++) if (strcmp(out.f[k].key, f.key) == 0) return JsonErr::DuplicateKey;
    while (i < len && detail::isWs(data[i])) i++;
    if (i >= len || data[i] != ':') return JsonErr::Syntax;
    i++;
    while (i < len && detail::isWs(data[i])) i++;
    if (i >= len) return JsonErr::Syntax;
    if (data[i] == '"') {
      i++;
      JsonErr e = detail::parseString(data, len, i, f.v.str, sizeof(f.v.str), &f.v.len);
      if (e != JsonErr::Ok) return e;
      f.v.type = JType::String;
    } else if (data[i] == '-' || (data[i] >= '0' && data[i] <= '9')) {
      JsonErr e = detail::parseInteger(data, len, i, f.v.num);
      if (e != JsonErr::Ok) return e;
      f.v.type = JType::Int;
    } else if (i + 4 <= len && memcmp(data + i, "true", 4) == 0) {
      f.v.type = JType::Bool;
      f.v.b = true;
      i += 4;
    } else if (i + 5 <= len && memcmp(data + i, "false", 5) == 0) {
      f.v.type = JType::Bool;
      f.v.b = false;
      i += 5;
    } else {
      return JsonErr::Syntax;
    }
    out.n++;
    while (i < len && detail::isWs(data[i])) i++;
    if (i >= len) return JsonErr::Syntax;
    if (data[i] == ',') { i++; continue; }
    if (data[i] == '}') { i++; break; }
    return JsonErr::Syntax;
  }
  while (i < len && detail::isWs(data[i])) i++;
  return i == len ? JsonErr::Ok : JsonErr::Syntax;
}

inline const JVal *findField(const JMsg &m, const char *key) {
  for (int i = 0; i < m.n; i++) if (strcmp(m.f[i].key, key) == 0) return &m.f[i].v;
  return nullptr;
}

// ---- commands --------------------------------------------------------------
enum class CmdKind { None = 0, Say, Mood, Anim, Chat, AlarmSet, AlarmOff };

enum class CmdErr {
  None = 0,
  BadJson, TooBig,            // silent
  MissingId, BadId, MissingTs, BadTs, Expired, Future,   // silent (cannot ack safely)
  NoClock, UnknownCmd, UnknownField, MissingField,
  BadText, BadMood, BadAnim, BadHour, BadMinute, BadDaily,  // acked as errors
};

struct Command {
  CmdKind kind;
  char id[kMaxIdBytes + 1];
  char text[kMaxTextBytes + 1];
  char mood[16];
  int anim;
  int hour;
  int minute;
  bool daily;
};

inline bool fieldAllowed(CmdKind k, const char *key) {
  if (strcmp(key, "id") == 0 || strcmp(key, "ts") == 0 || strcmp(key, "cmd") == 0) return true;
  switch (k) {
    case CmdKind::Say: return strcmp(key, "text") == 0 || strcmp(key, "mood") == 0;
    case CmdKind::Mood: return strcmp(key, "mood") == 0;
    case CmdKind::Anim: return strcmp(key, "anim") == 0;
    case CmdKind::Chat: return strcmp(key, "text") == 0;
    case CmdKind::AlarmSet: return strcmp(key, "hour") == 0 || strcmp(key, "minute") == 0 || strcmp(key, "daily") == 0;
    case CmdKind::AlarmOff: return false;
    default: return false;
  }
}

inline bool parseCommand(const JMsg &m, long long nowSec, Command &out, CmdErr *errOut = nullptr) {
  auto fail = [&](CmdErr e) { if (errOut) *errOut = e; return false; };
  if (errOut) *errOut = CmdErr::None;
  memset(&out, 0, sizeof(out));
  out.kind = CmdKind::None;

  const JVal *v = findField(m, "id");
  if (!v) return fail(CmdErr::MissingId);
  if (v->type != JType::String || !validCmdId(v->str)) return fail(CmdErr::BadId);
  memcpy(out.id, v->str, v->len + 1);

  v = findField(m, "ts");
  if (!v) return fail(CmdErr::MissingTs);
  if (v->type != JType::Int) return fail(CmdErr::BadTs);
  if (nowSec < 1700000000LL) return fail(CmdErr::NoClock);
  if (nowSec - v->num > kMaxSkewSec) return fail(CmdErr::Expired);
  if (v->num - nowSec > kMaxSkewSec) return fail(CmdErr::Future);

  v = findField(m, "cmd");
  if (!v) return fail(CmdErr::MissingField);
  if (v->type != JType::String) return fail(CmdErr::UnknownCmd);
  if (strcmp(v->str, "say") == 0) out.kind = CmdKind::Say;
  else if (strcmp(v->str, "mood") == 0) out.kind = CmdKind::Mood;
  else if (strcmp(v->str, "anim") == 0) out.kind = CmdKind::Anim;
  else if (strcmp(v->str, "chat") == 0) out.kind = CmdKind::Chat;
  else if (strcmp(v->str, "alarm") == 0) out.kind = CmdKind::AlarmSet;
  else if (strcmp(v->str, "alarm_off") == 0) out.kind = CmdKind::AlarmOff;
  else return fail(CmdErr::UnknownCmd);

  for (int i = 0; i < m.n; i++) {
    if (!fieldAllowed(out.kind, m.f[i].key)) return fail(CmdErr::UnknownField);
  }

  const JVal *t = nullptr;
  switch (out.kind) {
    case CmdKind::Say:
    case CmdKind::Chat:
      t = findField(m, "text");
      if (!t) return fail(CmdErr::MissingField);
      if (t->type != JType::String || t->len == 0) return fail(CmdErr::BadText);
      memcpy(out.text, t->str, t->len + 1);
      if (out.kind == CmdKind::Say) {
        const JVal *mo = findField(m, "mood");
        if (mo) {
          if (mo->type != JType::String || !moodValid(mo->str)) return fail(CmdErr::BadMood);
          memcpy(out.mood, mo->str, mo->len + 1);
        } else {
          snprintf(out.mood, sizeof(out.mood), "happy");
        }
      }
      break;
    case CmdKind::Mood: {
      const JVal *mo = findField(m, "mood");
      if (!mo) return fail(CmdErr::MissingField);
      if (mo->type != JType::String || !moodValid(mo->str)) return fail(CmdErr::BadMood);
      memcpy(out.mood, mo->str, mo->len + 1);
      break;
    }
    case CmdKind::Anim: {
      const JVal *a = findField(m, "anim");
      if (!a) return fail(CmdErr::MissingField);
      if (a->type != JType::Int) return fail(CmdErr::BadAnim);
      if (a->num < 0 || a->num >= kAnimCount) return fail(CmdErr::BadAnim);
      out.anim = (int)a->num;
      break;
    }
    case CmdKind::AlarmSet: {
      const JVal *h = findField(m, "hour");
      const JVal *mi = findField(m, "minute");
      if (!h || !mi) return fail(CmdErr::MissingField);
      if (h->type != JType::Int || h->num < 0 || h->num > 23) return fail(CmdErr::BadHour);
      if (mi->type != JType::Int || mi->num < 0 || mi->num > 59) return fail(CmdErr::BadMinute);
      out.hour = (int)h->num;
      out.minute = (int)mi->num;
      const JVal *d = findField(m, "daily");
      if (d) {
        if (d->type != JType::Bool) return fail(CmdErr::BadDaily);
        out.daily = d->b;
      } else {
        out.daily = true;
      }
      break;
    }
    case CmdKind::AlarmOff:
      break;
    default:
      return fail(CmdErr::BadJson);
  }
  return true;
}

// Only these errors get an error reply; expired/duplicate/oversize/retained
// frames stay silent (no amplification for replayed or malformed traffic).
inline bool cmdErrReplyable(CmdErr e) {
  switch (e) {
    case CmdErr::NoClock:
    case CmdErr::UnknownCmd:
    case CmdErr::UnknownField:
    case CmdErr::MissingField:
    case CmdErr::BadText:
    case CmdErr::BadMood:
    case CmdErr::BadAnim:
    case CmdErr::BadHour:
    case CmdErr::BadMinute:
    case CmdErr::BadDaily:
      return true;
    default:
      return false;
  }
}

inline const char *cmdErrCode(CmdErr e) {
  switch (e) {
    case CmdErr::NoClock: return "clock";
    case CmdErr::UnknownCmd: return "unknown cmd";
    case CmdErr::UnknownField: return "unknown field";
    case CmdErr::MissingField: return "missing field";
    case CmdErr::BadText: return "bad text";
    case CmdErr::BadMood: return "bad mood";
    case CmdErr::BadAnim: return "bad anim";
    case CmdErr::BadHour: return "bad hour";
    case CmdErr::BadMinute: return "bad minute";
    case CmdErr::BadDaily: return "bad daily";
    default: return "bad command";
  }
}

// ---- duplicate id ring -----------------------------------------------------
class Dedupe {
 public:
  void clear() { memset(ids_, 0, sizeof(ids_)); next_ = 0; count_ = 0; }
  bool seen(const char *id) const {
    if (!id || !id[0]) return false;
    for (size_t i = 0; i < count_; i++) if (strcmp(ids_[i], id) == 0) return true;
    return false;
  }
  void remember(const char *id) {
    if (!id || !id[0]) return;
    snprintf(ids_[next_], sizeof(ids_[next_]), "%s", id);
    next_ = (next_ + 1) % kDedupeSlots;
    if (count_ < kDedupeSlots) count_++;
  }
 private:
  char ids_[kDedupeSlots][kMaxIdBytes + 1] = {};
  size_t next_ = 0;
  size_t count_ = 0;
};

// ---- rate limiter: burst of 5, one new command per 2 s ---------------------
class RateLimiter {
 public:
  static const int kCapacity = 5;
  static const uint32_t kRefillMs = 2000;
  void reset() { tokens_ = kCapacity; lastMs_ = 0; inited_ = false; }
  bool allow(uint32_t nowMs) {
    if (!inited_) { inited_ = true; tokens_ = kCapacity; lastMs_ = nowMs; }
    uint32_t elapsed = nowMs - lastMs_;                 // wrap-safe unsigned
    if (elapsed >= kRefillMs) {
      uint32_t add = elapsed / kRefillMs;
      if (add >= (uint32_t)kCapacity) { tokens_ = kCapacity; lastMs_ = nowMs; }
      else {
        tokens_ = (tokens_ + add > kCapacity) ? kCapacity : tokens_ + add;
        lastMs_ += add * kRefillMs;
      }
    }
    if (tokens_ <= 0) return false;
    tokens_--;
    return true;
  }
  int tokens() const { return tokens_; }
 private:
  int tokens_ = kCapacity;
  uint32_t lastMs_ = 0;
  bool inited_ = false;
};

// ---- read-only local answers allowed in remote chat ------------------------
// Remote chat must never run local intents that change state or use hardware.
// The only local shortcut is the clock (read-only); everything else, including
// "sterge wifi", "ce vezi" (camera), "restart", alarm, WoL, sleep or settings,
// goes to the AI as plain text.
enum class LocalKind { None = 0, Time };

inline LocalKind localChatKind(const char *msg) {
  std::string n = norm_text(msg ? msg : "");
  if (n.empty()) return LocalKind::None;
  if (n == "ceas" || n == "ora" || n.find("cat e ceasul") != std::string::npos ||
      n.find("cat este ora") != std::string::npos || has_words(n, "ce ora") ||
      has_words(n, "cat e ora") || has_words(n, "cat este ceasul")) return LocalKind::Time;
  return LocalKind::None;
}

// ---- JSON writers ----------------------------------------------------------
namespace detail {
struct Out {
  char *buf;
  size_t cap;
  size_t n;
};
inline void put(Out &o, const char *s) {
  if (!o.buf || o.cap == 0) return;
  while (*s && o.n + 1 < o.cap) o.buf[o.n++] = *s++;
  o.buf[o.n] = '\0';
}
inline void putEsc(Out &o, const char *s, size_t maxBytes = (size_t)-1) {
  if (!s) return;
  size_t used = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p;) {
    unsigned char c = *p;
    // UTF-8 sequence length from the lead byte; a multi-byte character is
    // copied whole or not at all, so truncation never cuts it in half.
    size_t seq = 1;
    if (c >= 0xF0) seq = 4;
    else if (c >= 0xE0) seq = 3;
    else if (c >= 0xC0) seq = 2;
    size_t avail = 1;
    while (avail < seq && p[avail]) avail++;
    if (avail < seq) seq = avail;                         // broken input: pass through
    if (used + seq > maxBytes) break;
    if (seq == 1) {
      char tmp[8];
      if (c == '"') snprintf(tmp, sizeof(tmp), "\\\"");
      else if (c == '\\') snprintf(tmp, sizeof(tmp), "\\\\");
      else if (c == '\n') snprintf(tmp, sizeof(tmp), "\\n");
      else if (c == '\r') snprintf(tmp, sizeof(tmp), "\\r");
      else if (c == '\t') snprintf(tmp, sizeof(tmp), "\\t");
      else if (c < 0x20) snprintf(tmp, sizeof(tmp), "\\u%04x", (unsigned)c);
      else { tmp[0] = (char)c; tmp[1] = '\0'; }
      put(o, tmp);
    } else {
      for (size_t k = 0; k < seq; k++) {
        char tmp[2] = {(char)p[k], '\0'};
        put(o, tmp);
      }
    }
    used += seq;
    p += seq;
  }
}
inline void putQuoted(Out &o, const char *s, size_t maxBytes = (size_t)-1) {
  put(o, "\"");
  putEsc(o, s, maxBytes);
  put(o, "\"");
}
}  // namespace detail

// {"id":"..","ok":true[,"text":".."][,"mood":".."][,"error":".."]}
inline size_t formatReply(char *out, size_t cap, const char *id, bool ok,
                          const char *error, const char *text, const char *mood) {
  detail::Out o{out, cap, 0};
  if (out && cap) out[0] = '\0';
  detail::put(o, "{\"id\":");
  detail::putQuoted(o, id ? id : "");
  detail::put(o, ok ? ",\"ok\":true" : ",\"ok\":false");
  if (text && text[0]) {
    detail::put(o, ",\"text\":");
    detail::putQuoted(o, text, kMaxReplyBytes);
  }
  if (mood && mood[0]) {
    detail::put(o, ",\"mood\":");
    detail::putQuoted(o, mood);
  }
  if (error && error[0]) {
    detail::put(o, ",\"error\":");
    detail::putQuoted(o, error);
  }
  detail::put(o, "}");
  return o.n;
}

// {"online":true} or {"online":false,"reason":"ai_ram"}
inline size_t formatState(char *out, size_t cap, bool online, const char *reason) {
  detail::Out o{out, cap, 0};
  if (out && cap) out[0] = '\0';
  detail::put(o, online ? "{\"online\":true" : "{\"online\":false");
  if (!online && reason && reason[0]) {
    detail::put(o, ",\"reason\":");
    detail::putQuoted(o, reason);
  }
  detail::put(o, "}");
  return o.n;
}

}  // namespace remote
