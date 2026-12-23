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
