#!/usr/bin/env bash
# Sync firmware/idf/main/index.html into the generated panel_html.h included by
# webserver.cpp. AGENTS.md rule: edit index.html, run this script, then test.
set -euo pipefail
cd "$(dirname "$0")/.."
python3 - <<'PY'
import pathlib
import re

html = pathlib.Path('firmware/idf/main/index.html').read_text(encoding='utf-8')
header_path = pathlib.Path('firmware/idf/main/panel_html.h')
header = '#pragma once\n\nstatic const char INDEX_HTML[] = R"DESKBOT_HTML(' + html + ')DESKBOT_HTML";\n'
if not header_path.exists() or header_path.read_text(encoding='utf-8') != header:
    header_path.write_text(header, encoding='utf-8')
    print('Updated: panel_html.h now embeds the current index.html')
else:
    print('OK: panel_html.h already in sync with index.html')

cpp_path = pathlib.Path('firmware/idf/main/webserver.cpp')
cpp = cpp_path.read_text(encoding='utf-8')
had_include = '#include "panel_html.h"' in cpp
if not had_include:
    cpp = cpp.replace('#include "webserver.h"\n', '#include "webserver.h"\n#include "panel_html.h"\n', 1)
cpp, replacements = re.subn(
    r'static const char INDEX_HTML\[\] = R"DESKBOT_HTML\(.*?\)DESKBOT_HTML";\n?',
    '',
    cpp,
    count=1,
    flags=re.S,
)
if replacements == 0 and not had_include:
    raise SystemExit('FAIL: DESKBOT_HTML raw string not found in webserver.cpp')
if 'R"DESKBOT_HTML(' in cpp:
    raise SystemExit('FAIL: multiple DESKBOT_HTML raw strings found in webserver.cpp')
if cpp != cpp_path.read_text(encoding='utf-8'):
    cpp_path.write_text(cpp, encoding='utf-8')
    print('Updated: webserver.cpp now includes panel_html.h')
else:
    print('OK: webserver.cpp includes panel_html.h')
PY
