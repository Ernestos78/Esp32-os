> **Arhivă istorică** — înregistrarea unor runde vechi de lucru; nu mai descrie starea curentă a repo-ului. Pentru instrucțiunile actuale vezi `README.md` și `AGENTS.md`.

# Deskbot ESP32-S3 — Applied Patches Log (`PATCHES.md`)

All **13 complete files** from the manifest plus `index.html` were placed verbatim without changing their logic, and all **7 patches** below were merged into the existing ESP-IDF 5.4.x firmware files using the real repository symbols.

> Hardware note: Deskbot has **no speaker, no DAC, and no I2S audio output**. No audio output code was added.

## Complete Files Added / Updated Verbatim
1. `firmware/idf/main/thermal.h`
2. `firmware/idf/main/thermal.cpp`
3. `firmware/idf/main/behavior.h`
4. `firmware/idf/main/behavior.cpp`
5. `firmware/idf/main/overlay.h`
6. `firmware/idf/main/overlay.cpp`
7. `firmware/idf/main/ota.h`
8. `firmware/idf/main/ota.cpp`
9. `partitions.csv` and `firmware/idf/partitions.csv` (`ota_0` 3M, `ota_1` 3M, `model` 4M, `storage` 1M)
10. `sdkconfig.defaults` and `firmware/idf/sdkconfig.defaults`
11. `firmware/idf/main/CMakeLists.txt`
12. `.github/workflows/firmware.yml`
13. `create-zip.sh` (executable)
14. `firmware/idf/main/index.html` (embedded verbatim into `webserver.cpp`)

## The 7 Merged Patches

### Patch 1 — `firmware/idf/main/cam.h`
- Declared `void cam_sensor_standby(void);` inside `extern "C"`.

### Patch 2 — `firmware/idf/main/cam.c`
- Added includes for `thermal.h`, `behavior.h`, and `overlay.h`.
- Implemented `cam_sensor_standby()` (OV5640 register `0x3008` software standby `0x42`, marks `camSleeping = true`).
- Added `presence_state_t` / `presence_update(y_plane, w, h)` with hysteresis and streak tracking calling `behavior_trigger_attention(gx, gy)`.
- Guarded `cam_photo()` and `presTask()` (both Eco and Continuous loops) with `thermal_cam_allowed()` / `thermal_cam_mark_active()` / `thermal_cam_mark_standby()`, pushing a high-priority overlay warning when `THERMAL_CRITICAL`.
- Updated `cam_set_mode()` to call `thermal_cam_set_continuous(mode == 2)` and place the sensor in standby when leaving mode `2`.

### Patch 3 — `firmware/idf/main/ai.h`
- Added `vision_mode_t` enum (`VISION_SEE`, `VISION_READ`, `VISION_DEFECT`, `VISION_COUNT`).
- Declared `ai_vision_prompt(vision_mode_t mode)` and `ai_dispatch_local(...)`.

### Patch 4 — `firmware/idf/main/ai.cpp`
- Added includes (`overlay.h`, `behavior.h`, `thermal.h`, FreeRTOS, `esp_system.h`, `stdio.h`).
- Added 15-mood tag parsing (`MOOD_TAGS[15]`, `mood_id_from_tag`, `extract_reply_mood_and_text`).
- Added Romanian local command matching via `norm_text` normalization (`try_local_command`, `ai_vision_prompt`, `ai_dispatch_local`), using the real `net_ip()` and `config_erase_key()` helpers.
- Wired parsed replies and moods in `ai_chat()` and `ai_vision()` to `overlay_clear_low()`, `overlay_push(OVL_LOW, 4000, ...)`, and `behavior_on_mood()`.

### Patch 5 — `firmware/idf/main/config.c`
- Added `#define CFG_SCHEMA_VER 2` and `migrate_nvs()` called at the start of `config_load()`.

### Patch 6 — `firmware/idf/main/webserver.cpp`
- Added includes (`<atomic>`, `<cmath>`, `<cstring>`, `<cstdint>`, `"esp_heap_caps.h"`, `"thermal.h"`, `"behavior.h"`, `"ota.h"`).
- Updated CORS `Access-Control-Allow-Headers` to `"Content-Type, X-OTA-Token"` and added `Access-Control-Allow-Origin: *` on `onRoot()`.
- Replaced `INDEX_HTML` raw string body verbatim with `firmware/idf/main/index.html` while keeping chunked flash streaming (`sendChunkedFlash`) for safe delivery on ESP32-S3.
- Added `cam_state`, `soc_temp_c` (safe `null` when non-finite), `cam_active_ms_60s`, `behavior`, and `ota_pending` to the existing `std::string` JSON response in `onStatus()`.
- Added `thermal_handler` (`GET /api/thermal`) and `ota_handler` (`POST /api/ota`) with `size_t clen = 0; size_t received = 0;` declared before any `goto cleanup;` for valid C++ compilation, positive `content_len` check, and bounded `min(CHUNK, clen - received)` reads.
- Raised `hc.max_uri_handlers` from `24` to `28` and registered `GET /api/thermal` and `POST /api/ota`.

### Patch 7 — `firmware/idf/main/main.cpp`
- Added includes (`thermal.h`, `behavior.h`, `overlay.h`, `ota.h`).
- Added safe 15-mood name/ID helpers and `exprFromMoodName()` mapping moods `9..14` onto the existing 9-value `Expr` enum while preserving the exact mood string in status.
- Added `ota_verify_task` using real `net_connected()` and conditional task creation when `ota_pending_verify()` is true.
- Initialized `thermal_init()`, `overlay_init()`, `behavior_init()`, and `ota_init()` in `app_main()`.
- Wired `behavior_on_mic_trigger()`, `ai_dispatch_local()` + `ai_vision_prompt()`, `behavior_on_ai_start()`/`behavior_on_ai_done()`, `behavior_on_mood()`, and `behavior_tick(&bf)` + `overlay_tick()` + `overlay_pop_current(&ovl)` in the 40 FPS loop.
