#!/bin/bash
set -euo pipefail

echo "== Deskbot ZIP assembly =="

REQUIRED=(
  "firmware/idf/CMakeLists.txt"
  "firmware/idf/partitions.csv"
  "firmware/idf/sdkconfig.defaults"
  "firmware/idf/main/CMakeLists.txt"
  "firmware/idf/main/thermal.h"
  "firmware/idf/main/thermal.cpp"
  "firmware/idf/main/behavior.h"
  "firmware/idf/main/behavior.cpp"
  "firmware/idf/main/overlay.h"
  "firmware/idf/main/overlay.cpp"
  "firmware/idf/main/ota.h"
  "firmware/idf/main/ota.cpp"
  "firmware/idf/main/main.cpp"
  "firmware/idf/main/cam.c"
  "firmware/idf/main/ai.cpp"
  "firmware/idf/main/webserver.cpp"
  ".github/workflows/firmware.yml"
)

for f in "${REQUIRED[@]}"; do
  if [ ! -f "$f" ]; then
    echo "MISSING: $f"
    exit 1
  fi
done
echo "All required files present"

STAGE="deskbot-esp32s3-final"
rm -rf "$STAGE"
mkdir -p "$STAGE"

cp -a firmware "$STAGE/"
if [ -d phone ]; then cp -a phone "$STAGE/"; fi
rm -rf "$STAGE/firmware/idf/build" 2>/dev/null || true
find "$STAGE" -name "*.o" -o -name "*.a" -o -name "*.elf" -o -name "*.map" 2>/dev/null | xargs -r rm -f

cp -a partitions.csv sdkconfig.defaults LICENSE README.md "$STAGE/" 2>/dev/null || true
mkdir -p "$STAGE/.github/workflows"
cp -a .github/workflows/firmware.yml "$STAGE/.github/workflows/"

if [ -d "dist-bin" ]; then
  cp -a dist-bin "$STAGE/"
fi

cd "$STAGE"
zip -r -9 "../deskbot-esp32s3-final.zip" . -x "*.DS_Store" "*.git*"
cd ..
rm -rf "$STAGE"

echo "Created: deskbot-esp32s3-final.zip"
ls -lh deskbot-esp32s3-final.zip
