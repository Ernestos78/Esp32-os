# AGENTS.md — context pentru agentul care lucrează pe acest repo

## Ce este proiectul
Robot de birou „Deskbot” pe **ESP32-S3**: firmware **ESP-IDF 5.x** în `firmware/idf`
(C și C++17), panou web embedded (`firmware/idf/main/index.html`), plus un front-end
Vite/TS separat în `src/` (nu face parte din firmware).

## Build & test
```bash
# firmware (necesită ESP-IDF 5.4 exportat în shell)
cd firmware/idf && idf.py set-target esp32s3 && idf.py build

# teste pe PC, fără placă și fără ESP-IDF (gcc/g++/node/python3)
bash tests/run.sh

# Deskbot Studio (server.ts + src/; cere Node >= 22.18)
npm ci && npm run typecheck && npm test && npm run build

# unelte de sincronizare (CI verifică ambele)
python3 tools/build_patch.py    # regenerează data/deskbot_patch.json din repo
bash tools/sync-panel.sh        # generează panel_html.h din index.html
```
`tests/run.sh` compilează modulele reale (`thermal.cpp`, `cam.c`, `overlay.cpp`,
`intent.cpp`, `textutil.h`, `ota_auth.h`) împotriva stub-urilor din `tests/stubs/`,
rulează testele, apoi face un sweep de sintaxă pe toate fișierele din
`firmware/idf/main` și verifică panoul (HTML identic + `node --check`), absența
folderelor `phone/`/`deskbot/` și egalitatea căilor din bundle cu căile din repo.
Stub-urile mai vechi pentru verificări ad-hoc sunt în `tools/idf_stubs/`.
Sursa unică de adevăr a firmware-ului este `firmware/idf/`. Folderul `phone/` a fost
șters definitiv (server Python nefolosit de firmware); CI eșuează dacă reapare.
CI (`.github/workflows/firmware.yml`) rulează `tests/run.sh` în jobul `host-tests`
înainte de build-ul ESP-IDF.

## Reguli de lucru
- **Nu modifica pinout-ul GPIO** și nu schimba harta hardware; schimbările trebuie să
  fie chirurgicale.
- `firmware/idf/main/index.html` este **oglindit octet cu octet** în `panel_html.h`
  (raw string `R"DESKBOT_HTML(...)DESKBOT_HTML"`). După orice editare a panoului,
  rulează `bash tools/sync-panel.sh`; `tests/run.sh` eșuează dacă diferă.
- Modulele `main.cpp`, `ai.cpp` și `webserver.cpp` folosesc excepții recoverable pentru
  alocare; prinde `std::bad_alloc` la granițele HTTP/task și folosește `MutexGuard` pentru mutex-uri.
- Tabela de partiții (`firmware/idf/partitions.csv`): offset-uri aliniate la 4 KB,
  fără suprapuneri; `nvs` 0x9000, `otadata` 0xf000, `phy_init` 0x11000, `ota_0`
  0x20000, `ota_1` 0x320000, `model` 0x620000, `storage` 0xA20000.
- Logica pură (parsare text, intenții, auth) stă în headere/module separate
  (`textutil.h`, `intent.cpp`, `ota_auth.h`) ca să poată fi testată pe host.
- Erorile `esp_err_t` se tratează explicit (`esp_err_to_name`) și se loghează; nu
  introduce `ESP_ERROR_CHECK` în calea de boot (un reset e mai rău decât un log).
- Orice text afișat/rostit are buffer dimensionat explicit (`OVL_TEXT_MAX` = 256,
  `subtitle[320]`) și copieri cu `snprintf` pe `sizeof`.
- Secretele (chei API, utilizatorul și parola panoului) stau doar în NVS
  (`webuser`, `webpin`), niciodată în cod; lipsa credențialelor blochează panoul.
  OTA cere autentificarea Basic cu credențialele salvate și parola în `X-OTA-Token`.

## Module "prize-grade" (runda 2)
- `mem.h` — **orice** buffer mare (istoric AI, WAV/base64, răspuns HTTP) se alocă prin
  `mem::alloc()` (PSRAM first, fallback DRAM) și se eliberează cu `mem::release()`.
  Nu amesteca `heap_caps_malloc` cu `free()`.
- `ease.h` — mișcarea (ochi, clipit, arc) folosește `ease::smooth/chase/Spring`.
  `dt` vine din timpul real; nu reveni la `lerp` cu factor fix pe cadru.
- `power.h` — pacing-ul (60/30/15 fps) și contrastul OLED trec prin `power_tick()` +
  `power_contrast()`; orice input nou apelează `power_touch()`.
- `hud.h` — elementele din banda de sus (0..9 px) se desenează **după** față, ca să nu
  fie acoperite; `test_hud` verifică să nu iasă din ecran.
- `audiodsp.h` — semnalul microfonului trece prin `ads_dc_block` + `ads_soft_clip`;
  poarta de voce e `ads_is_speech()`; `audio_reset()` înainte de fiecare captură.
- `telemetry.h` — `/api/telemetry` se construiește cu `telemetry_json()` (fără alocări,
  NUL-safe). Nu adăuga JSON scris de mână în handler.
- Panoul: **fără resurse externe** (fără CDN de fonturi). `tests/run.sh` eșuează dacă
  apare un `src=`/`href=`/`@import` către `http(s)://`. Previzualizarea trebuie să
  reproducă `eyes.h` + `hud.h` (același `dt`, aceleași praguri).
- O singură sursă de adevăr: `firmware/idf/`. Folderele `deskbot/` și `phone/` au fost
  șterse complet; CI eșuează dacă reapar. Bundle-ul Studio (`data/deskbot_patch.json`)
  păstrează căile reale din repo (`firmware/idf/...`), fără prefix `deskbot/`. Nu
  adăuga un al doilea workflow - cel activ e `.github/workflows/firmware.yml`.
- Release: un tag `v*` publică automat binarele (`deskbot-merged.bin`, `firmware.bin`,
  `bootloader.bin`, `partition-table.bin`, `SHA256SUMS`) în GitHub Releases; pe orice
  build verde binarele sunt și artifact. Nu șterge jobul `release`.
- CI rulează pe `pull_request` **și** build-ul ESP-IDF (`espressif/idf:v5.4.3`, ccache);
  dacă schimbi `main/`, verifică și că `idf.py build` trece în PR.
- Teste: `bash tests/run.sh` (g++/gcc + node + python3, fără ESP-IDF); ~420 de
  verificări. Testele noi (`test_mem`, `test_ease`, `test_dsp`, `test_power`, `test_hud`,
  `test_motion`, `test_telemetry`, `test_anim`, `test_webguard`) rulează în același
  script.
