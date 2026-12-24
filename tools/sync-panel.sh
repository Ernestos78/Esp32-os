#!/usr/bin/env bash
# Sync firmware/idf/main/index.html into the raw string embedded in webserver.cpp.
# AGENTS.md rule: index.html is mirrored byte-for-byte inside webserver.cpp;
# edit index.html, run this script, then `bash tests/run.sh` to verify.
set -euo pipefail
cd "$(dirname "$0")/.."
python3 - <<'PY'
import re, pathlib
html = pathlib.Path('firmware/idf/main/index.html').read_text(encoding='utf-8')
p = pathlib.Path('firmware/idf/main/webserver.cpp')
cpp = p.read_text(encoding='utf-8')
# Same pattern tests/run.sh uses to compare the mirror.
new, n = re.subn(r'R"DESKBOT_HTML\((.*)\)DESKBOT_HTML"',
                 lambda m: 'R"DESKBOT_HTML(' + html + ')DESKBOT_HTML"',
                 cpp, count=1, flags=re.S)
if n != 1:
    raise SystemExit('FAIL: DESKBOT_HTML raw string not found in webserver.cpp')
if new == cpp:
    print('OK: webserver.cpp already in sync with index.html')
else:
    p.write_text(new, encoding='utf-8')
    print('Updated: webserver.cpp now embeds the current index.html')
PY
