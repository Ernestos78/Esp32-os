#!/usr/bin/env bash
# Host test suite: compiles the firmware modules that hold the security/runtime
# logic against tiny ESP-IDF stubs (tests/stubs) and runs them on the PC.
# Also verifies the embedded panel HTML is identical to index.html and that the
# panel JavaScript parses.
set -uo pipefail
cd "$(dirname "$0")"
FW=../firmware/idf/main
CXX=${CXX:-g++}
CC=${CC:-gcc}
OUT=${OUT:-$(mktemp -d)}
mkdir -p "$OUT"
FAILED=0

step() { printf '\n=== %s\n' "$*"; }
run() { step "$1"; shift; if "$@"; then :; else FAILED=1; fi; }

INC=(-I stubs -I "$FW")
CXXFLAGS=(-std=c++17 -Wall -Wextra -Wno-unused-parameter -fno-exceptions -O1 -g)
CFLAGS=(-std=c11 -Wall -Wextra -Wno-unused-parameter -O1 -g)

step "building host stubs"
$CXX "${CXXFLAGS[@]}" "${INC[@]}" -c stubs/host_rtos.cpp -o "$OUT/host_rtos.o" || exit 1

run "test_logic (text, durations, intents, OTA auth)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_logic test_logic.cpp $FW/intent.cpp && $OUT/test_logic"

run "test_assist (alarm + weather commands, schedule, cache)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_assist test_assist.cpp $FW/assist.cpp && $OUT/test_assist"

run "test_confirm (Sigur? Spune da dialog, 10 s window)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_confirm test_confirm.cpp $FW/confirm.cpp $OUT/host_rtos.o -lpthread && $OUT/test_confirm"

run "test_weather_net (offline, HTTP errors, 15-minute cache)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -I ../tools/idf_stubs -o $OUT/test_weather_net test_weather_net.cpp $FW/weather_net.cpp && $OUT/test_weather_net"

run "test_webguard (CSRF origin/host check)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_webguard test_webguard.cpp && $OUT/test_webguard"

# Body decoders: what turns a POST body into settings. Built with ASan/UBSan when
# the compiler has them, so an out-of-bounds read or signed overflow in the
# parsers fails here instead of corrupting NVS on the robot.
step "test_webparams (body decoders, fuzz, sanitizers when available)"
if $CXX "${CXXFLAGS[@]}" "${INC[@]}" -fsanitize=address,undefined -fno-omit-frame-pointer \
     -o "$OUT/test_webparams" test_webparams.cpp 2>/dev/null; then
  if ASAN_OPTIONS=detect_leaks=0 "$OUT/test_webparams"; then :; else FAILED=1; fi
else
  echo "NOTE: no ASan/UBSan support, running without"
  if $CXX "${CXXFLAGS[@]}" "${INC[@]}" -o "$OUT/test_webparams" test_webparams.cpp && "$OUT/test_webparams"; then :; else FAILED=1; fi
fi

run "test_b64 (RFC 4648, 512 KB body, round-trip)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_b64 test_b64.cpp && $OUT/test_b64"

run "test_overlay (long answers, priority, TTL)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_overlay test_overlay.cpp $FW/overlay.cpp $OUT/host_rtos.o -lpthread && $OUT/test_overlay"

run "test_thermal (SoC sensor + protection)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_thermal test_thermal.cpp $FW/thermal.cpp $OUT/host_rtos.o -lpthread && $OUT/test_thermal"

run "test_thermal_nosensor (sensor missing)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_thermal_nosensor test_thermal_nosensor.cpp $FW/thermal.cpp $OUT/host_rtos.o -lpthread && $OUT/test_thermal_nosensor"

run "test_mem (PSRAM-first policy + allocator)" bash -c \
  "$CXX ${CXXFLAGS[*]} -fexceptions ${INC[*]} -o $OUT/test_mem test_mem.cpp $OUT/host_rtos.o -lpthread && $OUT/test_mem"

run "test_ease (motion primitives)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_ease test_ease.cpp -lm && $OUT/test_ease"

run "test_dsp (audio soft clip / AGC / DC blocker)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_dsp test_dsp.cpp -lm && $OUT/test_dsp"

run "test_power (pacing, dimming, brightness ceiling)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_power test_power.cpp -lm && $OUT/test_power"

run "test_hud (icons stay in the top band)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_hud test_hud.cpp -lm && $OUT/test_hud"

run "test_motion (frame-rate independence, blink, speaking)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_motion test_motion.cpp -lm && $OUT/test_motion"

run "test_telemetry (JSON payload + truncation)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_telemetry test_telemetry.cpp -lm && $OUT/test_telemetry"

run "test_anim (every animation fits 128x64, triggers, smoothness)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_anim test_anim.cpp -lm && $OUT/test_anim"

run "test_behavior (pause/night mode, AI round-trip)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_behavior test_behavior.cpp $FW/behavior.cpp $OUT/host_rtos.o -lpthread && $OUT/test_behavior"

run "test_cam (capture/wake/validation)" bash -c \
  "$CC ${CFLAGS[*]} ${INC[*]} -c $FW/cam.c -o $OUT/cam_host.o && \
   $CXX ${CXXFLAGS[*]} ${INC[*]} -c test_cam.cpp -o $OUT/test_cam.o && \
   $CXX ${CXXFLAGS[*]} -o $OUT/test_cam $OUT/test_cam.o $OUT/cam_host.o $OUT/host_rtos.o -lpthread && $OUT/test_cam"

run "test_wol (Wake-on-LAN MAC parsing)" bash -c \
  "$CXX ${CXXFLAGS[*]} ${INC[*]} -o $OUT/test_wol test_wol.cpp && $OUT/test_wol"

# Remote-control rules: broker/device validation, strict JSON, command schema,
# 60 s replay window, duplicate-id ring, rate limiter, reply/state JSON and the
# read-only rule for remote chat (only the clock is answered locally).
step "test_remote (MQTT rules: validation, JSON, schema, 60 s window, dedupe, rate limit, read-only chat)"
if $CXX "${CXXFLAGS[@]}" "${INC[@]}" -fsanitize=address,undefined -fno-omit-frame-pointer \
     -o "$OUT/test_remote" test_remote.cpp 2>/dev/null; then
  if ASAN_OPTIONS=detect_leaks=0 "$OUT/test_remote"; then :; else FAILED=1; fi
else
  echo "NOTE: no ASan/UBSan support, running without"
  if $CXX "${CXXFLAGS[@]}" "${INC[@]}" -o "$OUT/test_remote" test_remote.cpp && "$OUT/test_remote"; then :; else FAILED=1; fi
fi

step "syntax: every firmware source compiles against the stubs"
for src in "$FW"/*.c; do
  printf '  %-34s ' "$(basename "$src")"
  if $CC -std=gnu11 -fsyntax-only -Wall -Wextra -Wno-unused-parameter "${INC[@]}" -I ../tools/idf_stubs "$src"; then
    echo OK
  else
    echo FAIL; FAILED=1
  fi
done
for src in "$FW"/*.cpp; do
  printf '  %-34s ' "$(basename "$src")"
  case "$(basename "$src")" in
    main.cpp|ai.cpp|webserver.cpp) EXC=-fexceptions ;;
    *) EXC=-fno-exceptions ;;
  esac
  # Match the per-source ESP-IDF exception/RTTI configuration used by build-idf.
  if $CXX -std=gnu++17 "$EXC" -fno-rtti -fsyntax-only -Wall -Wextra \
     -Wno-unused-parameter "${INC[@]}" -I ../tools/idf_stubs "$src"; then
    echo OK
  else
    echo FAIL; FAILED=1
  fi
done

step "panel: embedded HTML matches index.html"
if python3 - "$FW" <<'PY'
import re, sys
fw = sys.argv[1]
panel = open(fw + '/panel_html.h', encoding='utf-8').read()
server = open(fw + '/webserver.cpp', encoding='utf-8').read()
html = open(fw + '/index.html', encoding='utf-8').read()
if '#include "panel_html.h"' not in server:
    print("FAIL: webserver.cpp does not include panel_html.h"); sys.exit(1)
m = re.search(r'R"DESKBOT_HTML\((.*)\)DESKBOT_HTML"', panel, re.S)
if not m:
    print("FAIL: panel HTML raw string not found in panel_html.h"); sys.exit(1)
if m.group(1) != html:
    print("FAIL: panel_html.h embeds a different index.html (%d vs %d bytes)"
          % (len(m.group(1)), len(html))); sys.exit(1)
print("OK: panel HTML identical (%d bytes)" % len(html))
PY
then :; else FAILED=1; fi

step "docs: every registered HTTP route is documented in README.md"
if python3 - "$FW" <<'PY'
import re, sys
cpp = open(sys.argv[1] + '/webserver.cpp', encoding='utf-8').read()
readme = open('../README.md', encoding='utf-8').read()
routes = sorted(set(re.findall(r'reg\("([^"]+)"', cpp)))
missing = [r for r in routes if r != '/api/*' and ('| `%s`' % r) not in readme]
if missing:
    print("FAIL: undocumented routes:", missing)
    sys.exit(1)
print("OK: %d routes documented" % (len(routes) - 1))
PY
then :; else FAILED=1; fi

step "docs: partitions.csv matches the README table"
if python3 - "$FW" <<'PY'
import sys
rows = []
for line in open(sys.argv[1] + '/../partitions.csv', encoding='utf-8'):
    line = line.strip()
    if not line or line.startswith('#'):
        continue
    f = [x.strip() for x in line.split(',')]
    rows.append((f[0], f[3]))
readme = open('../README.md', encoding='utf-8').read()
missing = [(n, o) for n, o in rows if ('| `%s`' % n) not in readme or ('`%s`' % o) not in readme]
if missing:
    print("FAIL: partitions missing/stale in README:", missing)
    sys.exit(1)
print("OK: %d partitions documented with the right offsets" % len(rows))
PY
then :; else FAILED=1; fi

step "bundle: data/deskbot_patch.json matches the live repo"
if python3 ../tools/build_patch.py --check && python3 - <<'PY'
import json, pathlib
root = pathlib.Path('..').resolve()
d = json.loads((root / 'data/deskbot_patch.json').read_text(encoding='utf-8'))
bad = [k for k in d['files'] if k.startswith('deskbot/') or k.startswith('phone/') or not (root / k).is_file()]
if bad:
    raise SystemExit('FAIL: bundle keys are not exact existing repo paths: %s' % bad[:5])
print('OK: every bundle path is a real repo file (no deskbot/ prefix, no phone/)')
PY
then :; else FAILED=1; fi

step "structure: removed phone/ server and legacy root duplicates stay removed"
if [ ! -e ../phone ] && [ ! -e ../deskbot ] && [ ! -e ../partitions.csv ] && [ ! -e ../sdkconfig.defaults ]; then
  echo "OK: phone/, deskbot/ and duplicate root partition/sdkconfig files are absent"
else
  echo "FAIL: legacy folder or duplicate root file present"; FAILED=1
fi

step "panel: stays 100% offline (no external resources)"
if python3 - "$FW" <<'PY'
import re, sys
html = open(sys.argv[1] + '/index.html', encoding='utf-8').read()
bad = re.findall(r'(?:src|href)\s*=\s*["\'](https?://[^"\']+)', html)
bad += re.findall(r'@import\s+url\(\s*["\']?(https?://[^"\')]+)', html)
if bad:
    print("FAIL: panel loads external resources:", bad[:5]); sys.exit(1)
print("OK: panel is fully self-contained")
PY
then :; else FAILED=1; fi

step "panel: JavaScript syntax"
if command -v node >/dev/null 2>&1; then
  python3 - "$FW" > "$OUT/panel.js" <<'PY'
import re, sys
html = open(sys.argv[1] + '/index.html', encoding='utf-8').read()
print("\n;\n".join(re.findall(r'<script[^>]*>(.*?)</script>', html, re.S)))
PY
  if node --check "$OUT/panel.js"; then echo "OK: panel JS parses"; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "panel: live camera cadence fits the firmware thermal budget"
if command -v node >/dev/null 2>&1; then
  if node test_panel_live_cam.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "panel: camera request URL is built once (behavioural)"
if command -v node >/dev/null 2>&1; then
  if node test_panel_cam_url.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "panel: offline commands avoid retry and demo delays"
if command -v node >/dev/null 2>&1; then
  if node test_panel_offline.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "panel: survives status/config payloads from another firmware version"
if command -v node >/dev/null 2>&1; then
  if node test_panel_status.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "pwa: rules, MQTT codec, assets, CSP, parity with firmware"
if command -v node >/dev/null 2>&1; then
  if node test_remote_pwa.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "pwa: app behaviour over a fake WebSocket (connect, commands, replies, disconnect)"
if command -v node >/dev/null 2>&1; then
  if node test_remote_app.mjs; then :; else FAILED=1; fi
else
  echo "SKIP: node not installed"
fi

step "pwa: JavaScript syntax (ES modules)"
if command -v node >/dev/null 2>&1; then
  for f in ../docs/app.js ../docs/remote-core.js ../docs/mqtt-ws.js ../docs/sw.js; do
    printf '  %-28s ' "$(basename "$f")"
    if node --input-type=module --check < "$f"; then echo OK; else echo FAIL; FAILED=1; fi
  done
else
  echo "SKIP: node not installed"
fi

printf '\n'
if [ "$FAILED" -ne 0 ]; then echo "RESULT: FAILURES"; exit 1; fi
echo "RESULT: all host tests passed"
