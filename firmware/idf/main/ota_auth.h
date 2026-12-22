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

// A short or well-known password must never unlock firmware flashing.
inline bool panel_pin_is_weak(const char *pin) {
  if (!pin || strlen(pin) < 8) return true;
  static const char *weak[] = {"schimba-ma", "schimbama", "password", "parola", "parola123",
                               "12345678", "123456789", "deskbot", "admin", "qwertyui", "1234567890"};
  for (const char *w : weak) {
    if (strcasecmp(pin, w) == 0) return true;
  }
  return false;
}
