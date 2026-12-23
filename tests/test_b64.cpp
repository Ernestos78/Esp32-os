// SPDX-License-Identifier: GPL-2.0-or-later
// Host test for b64.h: RFC 4648 vectors, padding, a 384 KB body (the 12 s WAV
// upload) and a decode round-trip so the encoder is not only "valid looking".
#include "b64.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

static std::string enc(const std::string &s) {
  return b64::encode<std::string>((const uint8_t *)s.data(), s.size());
}

// Minimal decoder, intentionally independent from the encoder.
static bool dec(const std::string &in, std::string &out) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  out.clear();
  if (in.size() % 4) return false;
  for (size_t i = 0; i < in.size(); i += 4) {
    int a = val(in[i]), b = val(in[i + 1]);
    int c = in[i + 2] == '=' ? -2 : val(in[i + 2]);
    int d = in[i + 3] == '=' ? -2 : val(in[i + 3]);
    if (a < 0 || b < 0 || c == -1 || d == -1) return false;
    uint32_t v = ((uint32_t)a << 18) | ((uint32_t)b << 12) |
                 ((uint32_t)(c < 0 ? 0 : c) << 6) | (uint32_t)(d < 0 ? 0 : d);
    out.push_back((char)((v >> 16) & 0xff));
    if (c >= 0) out.push_back((char)((v >> 8) & 0xff));
    if (d >= 0) out.push_back((char)(v & 0xff));
    if ((c < 0 || d < 0) && i + 4 != in.size()) return false;  // padding only at the end
  }
  return true;
}

struct FakePsramString {   // same push_back/reserve/clear contract, not std::string
  std::string s;
  void clear() { s.clear(); }
  void reserve(size_t n) { s.reserve(n); }
  void push_back(char c) { s.push_back(c); }
  const char *c_str() const { return s.c_str(); }
  size_t size() const { return s.size(); }
};

int main() {
  CHECK(b64::encoded_len(0) == 0 && b64::encoded_len(1) == 4 && b64::encoded_len(2) == 4 &&
        b64::encoded_len(3) == 4 && b64::encoded_len(384000) == 512000, "encoded length formula");

  CHECK(enc("") == "", "empty input");
  CHECK(enc("f") == "Zg==", "one byte -> two padding chars");
  CHECK(enc("fo") == "Zm8=", "two bytes -> one padding char");
  CHECK(enc("foo") == "Zm9v", "three bytes -> no padding");
  CHECK(enc("foob") == "Zm9vYg==", "four bytes");
  CHECK(enc("fooba") == "Zm9vYmE=", "five bytes");
  CHECK(enc("foobar") == "Zm9vYmFy", "six bytes");
  CHECK(enc(std::string("\x00\xff\x10", 3)) == "AP8Q", "binary bytes, not just text");

  // HTTP Basic credential used by the panel: deskbot:<password>
  CHECK(enc("deskbot:AltfelDeParola1") == "ZGVza2JvdDpBbHRmZWxEZVBhcm9sYTE=",
        "panel Basic-auth credential encoding");

  // NULL data is safe (used by the encoder's early-out) and clears the target.
  {
    std::string out = "stale";
    b64::encode_into(out, nullptr, 0);
    CHECK(out.empty(), "NULL data clears the output");
  }
  // encode_into must replace, not append.
  {
    std::string out = "old";
    const uint8_t d[] = {'f', 'o', 'o'};
    b64::encode_into(out, d, 3);
    CHECK(out == "Zm9v", "encode_into replaces existing content");
  }
  // The container only needs clear/reserve/push_back (PSRAM string contract).
  {
    FakePsramString out;
    const uint8_t d[] = {'f', 'o', 'o', 'b', 'a', 'r'};
    b64::encode_into(out, d, sizeof d);
    CHECK(std::string(out.c_str()) == "Zm9vYmFy", "template container works");
  }

  // Every output character is from the RFC alphabet and the encoded length is exact.
  {
    std::string raw;
    for (int i = 0; i < 1024; i++) raw.push_back((char)((i * 31 + 7) & 0xff));
    std::string e = enc(raw);
    CHECK(e.size() == b64::encoded_len(raw.size()), "length matches for 1024 bytes");
    bool alphabet = true;
    for (char c : e) {
      if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') &&
          c != '+' && c != '/' && c != '=')
        alphabet = false;
    }
    CHECK(alphabet, "only RFC 4648 alphabet characters");
    std::string back;
    CHECK(dec(e, back) && back == raw, "round-trip 1024 random bytes");
  }

  // 12 s of 16 kHz mono PCM is 384000 bytes: the encoder must produce exactly
  // 512000 characters without truncation (this is the buffer that used to land
  // in internal DRAM and abort the firmware).
  {
    std::vector<uint8_t> raw(384000);
    for (size_t i = 0; i < raw.size(); i++) raw[i] = (uint8_t)((i * 7 + 3) & 0xff);
    std::string e = b64::encode<std::string>(raw.data(), raw.size());
    CHECK(e.size() == 512000, "full 12 s WAV encodes to 512000 chars");
    CHECK(e.compare(0, 16, "AwoRGB8mLTQ7QklQ") == 0, "large body head matches reference");
    CHECK(e.compare(e.size() - 16, 16, "r7a9xMvS2eDn7vX8") == 0, "large body tail matches reference");
    std::string back;
    CHECK(dec(e, back) && back.size() == raw.size() &&
          memcmp(back.data(), raw.data(), raw.size()) == 0, "round-trip the full WAV body");
  }

  printf("\n-- test_b64: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
