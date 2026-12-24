// SPDX-License-Identifier: GPL-3.0-or-later
// webguard.h — CSRF guard for the panel/portal handlers (host-testable).
//
// The panel and the setup portal accept state-changing POSTs (chat, reboot, save
// WiFi, OTA). Any web page the user happens to visit can fire such a request at
// http://deskbot.local with no CORS preflight, so the device has to check who is
// asking: a browser always sends `Origin` for a cross-origin POST, and it never
// matches our own `Host`.
#pragma once
#include <stddef.h>
#include <strings.h>
#include <string.h>

// DNS rebinding: a hostile domain that resolves to the robot sends a matching
// Origin and Host, so the panel also has to check the Host itself. Allowed: a
// numeric IPv4 address or our own name, with an optional ":port". No Host
// header (HTTP/1.0 tools) is allowed; browsers always send one.
inline bool host_allowed(const char *host) {
  if (!host || !host[0]) return false;
  size_t n = strcspn(host, ":");
  static const char *names[] = {"deskbot", "deskbot.local", "deskbot.lan", "deskbot.home"};
  for (const char *x : names)
    if (strlen(x) == n && strncasecmp(host, x, n) == 0) return true;
  int dots = 0, digits = 0;
  for (size_t i = 0; i < n; i++) {
    if (host[i] >= '0' && host[i] <= '9') { if (++digits > 3) return false; }
    else if (host[i] == '.' && digits) { dots++; digits = 0; }
    else return false;
  }
  return dots == 3 && digits > 0;
}

// Compares the authority part of an Origin header with the request Host header.
// No Origin (curl, esp-tool, same-origin navigation in older browsers) is allowed;
// "null"/file://, extension origins and foreign hosts are rejected.
inline bool origin_host_ok(const char *origin, const char *host) {
  if (!origin || !origin[0]) return true;
  if (!host || !host[0]) return false;
  const char *o = origin;
  if (strncasecmp(o, "http://", 7) == 0) o += 7;
  else if (strncasecmp(o, "https://", 8) == 0) o += 8;
  else return false;
  size_t ol = strlen(o), hl = strlen(host);
  while (ol && o[ol - 1] == '/') ol--;
  /* a browser drops ":80" from Origin but a client may keep it in Host */
  if (ol > 3 && strncmp(o + ol - 3, ":80", 3) == 0) ol -= 3;
  if (hl > 3 && strncmp(host + hl - 3, ":80", 3) == 0) hl -= 3;
  if (ol != hl) return false;
  return strncasecmp(o, host, hl) == 0;
}
