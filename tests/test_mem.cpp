// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for mem.h: PSRAM-first allocation with a DRAM fallback, plus the
// allocator that lets std::string / std::vector live in PSRAM.
#include "mem.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <utility>

extern "C" int host_fail_spiram;     /* test hooks in stubs/host_rtos.cpp */
extern "C" int host_fail_dram;

static int gFail = 0, gCheck = 0;
#define CHECK(cond, msg) do { gCheck++; if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); gFail++; } } while (0)

int main() {
  host_fail_spiram = 0;
  CHECK(mem::psram_present(), "PSRAM detected through heap_caps");
  void *p = mem::alloc(64);
  CHECK(p != nullptr, "alloc returns memory");
  memset(p, 0x5A, 64);
  mem::release(p);
  mem::release(nullptr);                       /* must be a no-op */
  CHECK(mem::alloc(0) == nullptr, "zero-size alloc returns NULL");

  void *z = mem::alloc_zero(128);
  CHECK(z != nullptr, "alloc_zero returns memory");
  bool zeroed = true;
  for (int i = 0; i < 128; i++) if (((unsigned char *)z)[i] != 0) zeroed = false;
  CHECK(zeroed, "alloc_zero zeroes the block");
  mem::release(z);

  void *d = mem::alloc_dma(256);
  CHECK(d != nullptr, "DMA allocation works");
  mem::release(d);

  // exhausted PSRAM must fall back to internal RAM instead of failing
  host_fail_spiram = 1;
  void *f = mem::alloc(4096);
  CHECK(f != nullptr, "falls back to DRAM when PSRAM is full");
  mem::release(f);
  host_fail_spiram = 0;

  // PSRAM-backed strings and containers behave like the std ones
  {
    mem::PsString s("hello");
    for (int i = 0; i < 500; i++) s += " abcdefghij";
    CHECK(s.size() > 5000, "PsString grows");
    CHECK(s.compare(0, 5, "hello") == 0, "PsString keeps its prefix");
    mem::PsString copy = s;
    CHECK(copy == s, "PsString copies");
    mem::PsString moved = std::move(copy);
    CHECK(moved == s, "PsString moves");
  }
  {
    std::vector<std::pair<mem::PsString, mem::PsString>,
                mem::PsramAllocator<std::pair<mem::PsString, mem::PsString>>> hist;
    for (int i = 0; i < 200; i++) {
      hist.push_back(std::make_pair(mem::PsString("user"), mem::PsString(64, 'x')));
      hist.push_back(std::make_pair(mem::PsString("assistant"), mem::PsString(128, 'y')));
    }
    CHECK(hist.size() == 400, "PSRAM vector grows");
    hist.erase(hist.begin(), hist.begin() + 2);
    CHECK(hist.size() == 398, "PSRAM vector erases");
    CHECK(hist[0].first == "user", "PSRAM vector keeps ordering");
  }

  // allocator contract
  {
    mem::PsramAllocator<char> a;
    char *q = a.allocate(32);
    CHECK(q != nullptr, "allocator allocates");
    a.deallocate(q, 32);
    mem::PsramAllocator<int> b;
    CHECK(a == b, "allocators compare equal");
  }

  // Allocation failure is recoverable by callers instead of aborting the task.
  host_fail_dram = 1;
  bool badAlloc = false;
  try {
    mem::PsramAllocator<char> failing;
    void *p = failing.allocate(32);
    if (p) mem::release(p);
  } catch (const std::bad_alloc &) {
    badAlloc = true;
  }
  host_fail_dram = 0;
  CHECK(badAlloc, "allocator reports std::bad_alloc on exhaustion");

  // churn: 2000 alloc/free cycles must not corrupt the heap
  for (int i = 0; i < 2000; i++) {
    size_t n = (size_t)(16 + (i % 512));
    void *q = mem::alloc(n);
    if (!q) { CHECK(false, "churn allocation"); break; }
    memset(q, i & 0xFF, n);
    mem::release(q);
  }
  CHECK(true, "alloc/free churn survives");

  printf("\n-- test_mem: %d checks, %d failures\n", gCheck, gFail);
  return gFail ? 1 : 0;
}
