// Host tests for webguard.h — the CSRF check used by the panel and the portal.
#include "webguard.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  // same authority, different notations
  CHECK(origin_host_ok(nullptr, "deskbot.local"));
  CHECK(origin_host_ok("", "deskbot.local"));
  CHECK(origin_host_ok("http://deskbot.local", "deskbot.local"));
  CHECK(origin_host_ok("http://deskbot.local/", "deskbot.local"));
  CHECK(origin_host_ok("http://192.168.4.1", "192.168.4.1"));
  CHECK(origin_host_ok("http://192.168.4.1:80", "192.168.4.1:80"));
  CHECK(origin_host_ok("HTTP://Deskbot.Local", "deskbot.local"));
  CHECK(origin_host_ok("http://deskbot.local", "deskbot.local:80"));
  CHECK(origin_host_ok("http://deskbot.local:80", "deskbot.local"));

  // drive-by from another site
  CHECK(!origin_host_ok("http://evil.example", "deskbot.local"));
  CHECK(!origin_host_ok("https://deskbot.local", "deskbot.local.evil.example"));
  CHECK(!origin_host_ok("http://deskbot.local.evil.com", "deskbot.local"));
  CHECK(!origin_host_ok("http://192.168.4.1:8080", "192.168.4.1"));
  CHECK(!origin_host_ok("null", "deskbot.local"));                 // file:// page
  CHECK(!origin_host_ok("chrome-extension://abcdef", "deskbot.local"));
  CHECK(!origin_host_ok("http://deskbot.local", nullptr));         // no Host at all

  // DNS rebinding: only an IP or our own name may be the Host
  CHECK(host_allowed("192.168.1.50"));
  CHECK(host_allowed("192.168.4.1:80"));
  CHECK(host_allowed("deskbot.local"));
  CHECK(host_allowed("DeskBot.lan:80"));
  CHECK(!host_allowed("evil.example"));
  CHECK(!host_allowed("deskbot.local.evil.com"));
  CHECK(!host_allowed("192.168.1.50.nip.io"));
  CHECK(!host_allowed("1.2.3"));

  printf(fails ? "test_webguard: %d FAILURES\n" : "test_webguard: ALL OK\n", fails);
  return fails ? 1 : 0;
}
