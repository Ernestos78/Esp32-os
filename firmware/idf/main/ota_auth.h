// SPDX-License-Identifier: GPL-3.0-or-later
// ota_auth.h — pure helpers for the OTA/panel password check (host-testable).
#pragma once
#include <stddef.h>
#include <string.h>
#include <strings.h>

inline bool secure_equals(const char *a, const char *b) {
  if (!a || !b) return false;
  size_t la = strlen(a), lb = strlen(b);
  unsigned diff = (unsigned)(la ^ lb);
  for (size_t i = 0; i < la || i < lb; i++) {
    unsigned ca = i < la ? (unsigned char)a[i] : 0;
    unsigned cb = i < lb ? (unsigned char)b[i] : 0;
    diff |= (ca ^ cb);
  }
  return diff == 0;
}

inline bool ci_starts_with(const char *hay, const char *needle) {
  if (!hay || !needle || !needle[0]) return false;
  return strncasecmp(hay, needle, strlen(needle)) == 0;
}

// Sliding-window lockout for password attempts (OTA token and panel Basic
// auth). Pure state + pure functions so the policy is host-testable; the
// caller supplies `now` in milliseconds (esp_timer_get_time()/1000).
struct auth_lock_t {
  int fails = 0;
  long long window_start_ms = 0;
  long long locked_until_ms = 0;
};

inline bool auth_lock_active(const auth_lock_t &l, long long now_ms) {
  return now_ms < l.locked_until_ms;
}

// Record one wrong-password attempt. After `max_fails` attempts inside
// `window_ms`, the route is locked for `lock_ms`; the counter restarts.
inline void auth_lock_fail(auth_lock_t &l, long long now_ms, int max_fails,
                           long long window_ms, long long lock_ms) {
  if (now_ms - l.window_start_ms > window_ms) l.fails = 0;
  if (l.fails == 0) l.window_start_ms = now_ms;
  if (++l.fails >= max_fails) {
    l.locked_until_ms = now_ms + lock_ms;
    l.fails = 0;
    l.window_start_ms = now_ms;
  }
}

inline void auth_lock_reset(auth_lock_t &l) { l = auth_lock_t{}; }

// A short or well-known password must never unlock firmware flashing.
inline bool panel_pin_is_weak(const char *pin) {
  if (!pin || strlen(pin) < 8) return true;
  bool visible = false, repeated = true;
  for (const char *p = pin; *p; p++) {
    if ((unsigned char)*p > ' ') visible = true;
    if (p != pin && *p != pin[0]) repeated = false;
  }
  if (!visible) return true;   /* spaces/control characters only */
  if (repeated) return true;   /* "aaaaaaaa" is not a password */
  static const char *weak[] = {"schimba-ma", "schimbama", "password", "parola", "parola123",
                               "12345678", "123456789", "deskbot", "admin", "qwertyui", "1234567890"};
  for (const char *w : weak) {
    /* "password1" and "parola-mea" are just as guessable as the bare word */
    if (ci_starts_with(pin, w)) return true;   /* "password1", "deskbot123" */
  }
  return false;
}

inline bool panel_user_is_valid(const char *user) {
  if (!user) return false;
  size_t n = strlen(user);
  if (n == 0 || n > 63) return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)user[i];
    if (c < 0x21 || c > 0x7e || c == ':') return false;
  }
  return true;
}

inline bool panel_login_valid(const char *user, const char *pin) {
  return panel_user_is_valid(user) && pin && pin[0] && strlen(pin) <= 127;
}

inline bool panel_credentials_valid(const char *user, const char *pin) {
  return panel_login_valid(user, pin) && !panel_pin_is_weak(pin);
}
