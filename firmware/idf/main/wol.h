// SPDX-License-Identifier: GPL-3.0-or-later
// wol.h — Wake-on-LAN MAC parsing (host-testable, used by net.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Parses "aa:bb:cc:dd:ee:ff" (also "-", "." or space separated, upper or lower
// case, separators optional). Returns false on any junk — nothing is silently
// ignored — and on the wrong digit count (exactly 12 hex digits = 6 bytes).
static inline bool wol_parse_mac(const char *mac, uint8_t out[6]) {
  if (!mac || !mac[0]) return false;
  int cnt = 0, hi = -1, digits = 0;
  bool bad = false;
  for (const char *p = mac; *p; p++) {
    char c = *p;
    int v = -1;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    if (v < 0) {
      /* only the usual MAC separators are allowed; junk used to be ignored */
      if ((c == ':' || c == '-' || c == '.' || c == ' ' || c == '\t') && hi < 0) continue;
      bad = true;
      break;
    }
    digits++;
    if (hi < 0) {
      hi = v;
    } else {
      if (cnt < 6) out[cnt++] = (uint8_t)((hi << 4) | v);
      hi = -1;
    }
  }
  if (bad || hi >= 0 || cnt != 6 || digits != 12) return false;
  return true;
}
