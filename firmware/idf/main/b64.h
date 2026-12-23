// SPDX-License-Identifier: GPL-3.0-or-later
// b64.h — allocation-free RFC 4648 base64 encoder.
//
// The output container is a template parameter so the firmware can encode a
// 512 KB WAV body into PSRAM (mem::PsString) instead of the internal heap. A
// std::string stays convenient for the tiny HTTP Basic header and the host
// tests; both share the exact same code path.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

namespace b64 {

inline size_t encoded_len(size_t n) { return ((n + 2) / 3) * 4; }

// Appends nothing: `out` is cleared first, so a caller can reuse its buffer.
template <class Str>
inline void encode_into(Str &out, const uint8_t *d, size_t n) {
  static const char T[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  out.clear();
  out.reserve(encoded_len(n));
  if (!d) return;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = ((uint32_t)d[i] << 16) |
                 ((i + 1 < n ? (uint32_t)d[i + 1] : 0) << 8) |
                 (i + 2 < n ? (uint32_t)d[i + 2] : 0);
    out.push_back(T[(v >> 18) & 63]);
    out.push_back(T[(v >> 12) & 63]);
    out.push_back(i + 1 < n ? T[(v >> 6) & 63] : '=');
    out.push_back(i + 2 < n ? T[v & 63] : '=');
  }
}

template <class Str = std::string>
inline Str encode(const uint8_t *d, size_t n) {
  Str out;
  encode_into(out, d, n);
  return out;
}

}  // namespace b64
