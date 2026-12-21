#!/bin/bash
set -euo pipefail

echo "== Deskbot ZIP assembly =="

REQUIRED=(
  "deskbot/firmware/idf/CMakeLists.txt"
  "deskbot/firmware/idf/partitions.csv"
  "deskbot/firmware/idf/sdkconfig.defaults"
  "deskbot/firmware/idf/main/CMakeLists.txt"
  "deskbot/firmware/idf/main/thermal.h"
  "deskbot/firmware/idf/main/thermal.cpp"
  "deskbot/firmware/idf/main/behavior.h"
  "deskbot/firmware/idf/main/behavior.cpp"
  "deskbot/firmware/idf/main/overlay.h"
  "deskbot/firmware/idf/main/overlay.cpp"
  "deskbot/firmware/idf/main/ota.h"
  "deskbot/firmware/idf/main/ota.cpp"
  "deskbot/firmware/idf/main/main.cpp"
  "deskbot/firmware/idf/main/cam.c"
  "deskbot/firmware/idf/main/ai.cpp"
  "deskbot/firmware/idf/main/webserver.cpp"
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

cp -a deskbot "$STAGE/"
rm -rf "$STAGE/deskbot/firmware/idf/build" 2>/dev/null || true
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
