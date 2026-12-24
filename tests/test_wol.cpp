// SPDX-License-Identifier: GPL-3.0-or-later
// test_wol.cpp — Wake-on-LAN MAC parsing (wol.h) on the host.
#include "wol.h"
#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  uint8_t m[6];

  // accepted forms
  CHECK(wol_parse_mac("aa:bb:cc:dd:ee:ff", m));
  CHECK(m[0] == 0xaa && m[1] == 0xbb && m[5] == 0xff);
  CHECK(wol_parse_mac("AA-BB-CC-DD-EE-FF", m) && m[0] == 0xaa && m[4] == 0xee);
  CHECK(wol_parse_mac("aabb.ccdd.eeff", m) && m[1] == 0xbb && m[3] == 0xdd);
  CHECK(wol_parse_mac("aabbccddeeff", m) && m[5] == 0xff);      // separators optional
  CHECK(wol_parse_mac("aa bb cc dd ee ff", m) && m[2] == 0xcc); // spaces work
  CHECK(wol_parse_mac("aa:bb:cc:dd:ee:ff:", m));                // trailing separator tolerated

  // rejected forms
  CHECK(!wol_parse_mac(nullptr, m));
  CHECK(!wol_parse_mac("", m));
  CHECK(!wol_parse_mac("aa:bb:cc:dd:ee", m));        // 5 bytes
  CHECK(!wol_parse_mac("aa:bb:cc:dd:ee:ff:11", m));  // 7 bytes (14 digits)
  CHECK(!wol_parse_mac("zz:bb:cc:dd:ee:ff", m));     // non-hex junk
  CHECK(!wol_parse_mac("aa:bb:cc:dd:ee:f", m));      // trailing half byte
  CHECK(!wol_parse_mac("aa:bb:cc:dd:ee:ffg", m));    // junk after a valid MAC
  CHECK(!wol_parse_mac("aa,bb,cc,dd,ee,ff", m));     // wrong separator

  printf(fails ? "test_wol: %d FAILURES\n" : "test_wol: ALL OK\n", fails);
  return fails ? 1 : 0;
}
