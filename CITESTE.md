> **Arhivă istorică** — înregistrarea unor runde vechi de lucru; nu mai descrie starea curentă a repo-ului. Pentru instrucțiunile actuale vezi `README.md` și `AGENTS.md`.

# Audit firmware Deskbot (ESP32-S3 / ESP-IDF) — reparații aplicate

Ultima actualizare: 2026-12-22. Documentul listează toate modificările făcute în
`firmware/idf` (și în CI), plus cum se rulează testele pe PC.

## Cum rulezi testele (fără placă)

```bash
bash tests/run.sh          # gcc/g++ + node + python3, fără ESP-IDF
```

Testele compilează modulele reale (`thermal.cpp`, `cam.c`, `overlay.cpp`,
`intent.cpp`, `textutil.h`, `ota_auth.h`) împotriva unor stub-uri mici de ESP-IDF
din `tests/stubs/`, apoi verifică:

| Test | Ce demonstrează |
|---|---|
| `test_logic` | durate vorbite („o oră și jumătate” = 5400 s), intenții (temperatură / ștergere WiFi), parola panoului (OTA), split overlay |
| `test_overlay` | răspunsurile lungi nu mai sunt tăiate la 95 de caractere, priorități, TTL, coadă plină |
| `test_thermal` | senzorul SoC pornește la boot, praguri WARN/LIMIT/CRITICAL, camera e oprită la căldură, citirile moarte nu mint |
| `test_thermal_nosensor` | dacă senzorul lipsește, robotul pornește în continuare (fără stare falsă de „fierbinte”) |
| `test_cam` | captura foto funcționează și după `sensor_standby`, retry pe `esp_camera_fb_get`, cadre non-JPEG respinse, blocare la supraîncălzire |
| `test_mem` | politica de memorie: PSRAM first, fallback pe DRAM, `PsString`/`PsramAllocator` |
| `test_ease` | primitivele de mișcare: smooth independent de frame-rate, arc stabil, saccade, clipire |
| `test_dsp` | limiter, DC blocker, AGC, fade, poartă de voce |
| `test_power` | pacing 60/30/15 fps, dimming, plafon de luminozitate |
| `test_hud` | HUD-ul rămâne în banda de 10 px pentru orice valori |
| `test_motion` | ochii arată la fel la 60 fps și la 12 fps; clipirea și vorbirea se văd |
| `test_telemetry` | `/api/telemetry` e JSON valid pentru orice buffer, `null` când lipsește senzorul |
| `test_anim` | fiecare animație (inclusiv `rain`, `wave`, `countdown`) se desenează complet în 128×64, triggerele de text, reluarea unui loop nu resetează ceasul, animațiile fixe se sting cu clipire |
| `test_webguard` | garda CSRF: o cerere din altă origine (`Origin` ≠ `Host`) e refuzată, `curl` fără `Origin` trece |
| syntax sweep | fiecare `*.c` / `*.cpp` din `firmware/idf/main` compilează cu `-Wall -Wextra` |
| panel checks | `webserver.cpp` conține exact `index.html`, JavaScript-ul trece `node --check` și panoul nu încarcă **nimic** din exterior |

CI: job nou `host-tests` în `.github/workflows/firmware.yml` rulează exact
`tests/run.sh`, deci regresiile se prind înainte de build-ul ESP-IDF.

---

# Runda 4 — securitate, robustețe și animații noi (2026-12-22)

A patra trecere: vânătoare de bug-uri în tot `firmware/idf`, harden pe partea de
web/OTA și 3 animații noi pe OLED. Nimic din pinout-ul hardware nu s-a schimbat.

## Critic / ridicat

| # | Fișier | Ce era greșit | Fix |
|---|---|---|---|
| 1 | `main.cpp` (`if (utterReady && !askBusy)`) | `utterReady` era coborât **înainte** de `askBusy = true`; `micTask` putea vedea ambele steaguri jos și începea să scrie în bufferul `pcm` exact cât timp worker-ul îl citea pentru STT → transcriere coruptă / „nu am înțeles” aleator | `askBusy` se ridică primul, apoi `utterReady = false`; pe ramura de eroare `utterReady` e curățat explicit |
| 2 | `main.cpp` (`postAnim`) | `pendEv/pendA/pendB` erau scrise din 3 task-uri (mic, worker AI, httpd) fără protecție → eveniment + argumente amestecate (ex. `EV_TIME` cu ora altui eveniment) | secțiune critică `portMUX_TYPE` la scriere și la consum (`takeAnimEvent`) |
| 3 | `main.cpp` (`bootListenUntil`) | `int64_t` scris de bucla UI și citit de `micTask`: pe Xtensa (32 biți) load-ul nu e atomic → citire ruptă, microfonul pornea sau ignora comanda aleator | acces doar prin `bootListenSet/Active/Consume`, sub `portMUX_TYPE` |
| 4 | `webserver.cpp` (`addCors`, `authTrampoline`) | `Access-Control-Allow-Origin: *` pe toate rutele + nici o verificare de origine → **CSRF**: orice site vizitat putea face `fetch('http://deskbot.local/api/...')` (reboot, ștergere WiFi, chat) și putea citi `/api/status` (SSID, IP) | fără wildcard; POST-urile cu `Origin` ≠ `Host` primesc `403` (`webguard.h`, testat pe host) |
| 5 | `webserver.cpp` (`ota_handler`) | client care se bloca la mijlocul upload-ului ținea handler-ul și lock-ul OTA la infinit; comparația tokenului nu era constant-time | deadline 4 min + 20 s fără progres → `408`, apoi slotul e eliberat; comparație cu `secure_equals()` |

## Mediu

| # | Fișier | Ce era greșit | Fix |
|---|---|---|---|
| 6 | `intent.cpp` | „nu vreau să ștergi wifi” / „fără să ștergi wifi” declanșau **ștergerea reală** a credențialelor; verbul `uita` singur era considerat ștergere | gardă de negație + `uita` contează doar cu obiectul lui („uita wifi/parola/datele/rețeaua”) |
| 7 | `portal.cpp` (`onSave`) | portalul de setup (AP deschis) accepta POST din orice origine și **ștergea** `mac`, `lowpins`, `highpins` dacă formularul nu le trimitea | aceeași gardă `Origin`/`Host`; câmpurile se scriu doar dacă sunt prezente și nevide |
| 8 | `anim_pack.h` (`arc`, `thick`) | cercurile de „ping” ieșeau din ecran (până la `y = -37`), razele becului (`idea`) ieșeau pe deasupra, notele muzicale erau tăiate sus: mii de pixeli desenați în afara panoului | clipare Liang-Barsky în `lineC/thick`; razele și notele încap în 128×64 |
| 9 | `main.cpp` (quota) | primul `askDone` după boot încărca la quota apelurile de autodetectare a modelelor făcute la pornire | primul eșantion doar inițializează contorul |
| 10 | `cam.c` (`cam_photo`) | Pauză oarbă de 650 ms + 4 cadre aruncate **la fiecare** poză, chiar și când senzorul nu era adormit → „ce vezi?”/„doar la poză” răspundeau lent | warm-up adaptiv: 0 ms + 1 cadru aruncat dacă senzorul e deja în flux, 350 ms + 3 cadre dacă a fost trezit; buget dur 400 ms / 1,2 s, 30 de încercări |
| 11 | `main.cpp` (`quotaAdd`) | Contorul de cereri API scria NVS la **fiecare** răspuns (uzură de flash) | scrie cel mult o dată pe minut și la schimbarea zilei |
| 12 | `main.cpp` (`webGetStatus`) | `cfg.ssid` era citit în afara mutex-ului care protejează restul câmpurilor | citit sub același `stateMux` |

## Animații (2–3 noi + îmbunătățiri)

| Animație | Eveniment | Când apare |
|---|---|---|
| `rain` (3,6 s) | `EV_RAIN` | „plouă”, „ploaie”, „ninsoare”, „burniță” — picături, stropi pe „pardoseală”, ochii se strâmbă |
| `wave` (1,8 s) | `EV_WAVE` | „salut”, „bună seara”, „hello” — clipire alternativă + mână care flutură |
| `countdown` (1,1 s) | `EV_COUNTDOWN` | ultimele 3 secunde din timer: cifră mare din 7 segmente + bară de progres |

Îmbunătățiri la cele 19 existente:

* animația cu durată fixă **nu mai e tăiată** la final: intră în același outro de
  130 ms ca `stop()` (o clipire), deci nu mai apare „cadru sărit”;
* re-trigger-ul unui loop deja activ (`EV_LISTEN`, `EV_THINKING`, `EV_SETUP`) **nu
  mai resetează ceasul** — imaginea nu mai sare înapoi la primul cadru;
* varianta cu parametri diferiți (ex. `EV_WIFI_OK` peste `EV_WIFI_CONNECTING`)
  repornește corect animația;
* `arc/thick` clipate → nici un pixel desenat în afara panoului.

# Runda 2 — „Perfecționare absolută” (2026-12-22)

A doua trecere peste `firmware/idf`, panoul web (`index.html` ↔ `webserver.cpp`) și
testele de pe PC. Runda 1 (mai jos) a reparat cele 9 bug-uri critice; runda 2 ridică
nivelul de execuție (mișcare, HUD, consum, telemetrie) și închide găurile rămase.

## Module noi (header-only, testate pe PC)

| Fișier | Ce face |
|---|---|
| `mem.h` | `PsString`, `PsramAllocator<T>`, `mem::alloc/alloc_zero/alloc_dma/release` — PSRAM first, fallback pe DRAM, plus hook-urile `cJSON_InitHooks` ca JSON-ul AI să nu mai roadă DRAM |
| `ease.h` | `smooth()` (independent de frame-rate), `cubic_in_out()` + varianta Q16, `Spring` (integrare cu sub-pași), `chase()` (saccade cu viteză limitată), `blink_envelope()` | 
| `power.h` | pacing adaptiv (60/30/15 fps), dimming lin cu prag 20 s, plafon de luminozitate, `power_contrast()` pentru OLED |
| `hud.h` | HUD pe banda de 10 px: microfon + nivel, bare WiFi, cronometru `MM:SS`, termometru, `busy` dots, `Zzz` |
| `audiodsp.h` | soft-knee limiter, DC blocker în Q8, AGC, fade, poartă de voce (`ads_is_speech`) |
| `telemetry.h` | snapshot JSON pur (fără alocări), NUL-safe la trunchiere, `null` pentru date lipsă |

## Integrare

- `eyes.h`: `setSpeaking()` / `setTalkLevel()`, interpolare exponențială, saccade cu
  viteză limitată, clipit asimetric cu lanțuri, arc dinamic, „nod” sincronizat cu vocea.
- `main.cpp`: bucla de randare refăcută — `dt` real, `power_tick` + `display_set_contrast`,
  HUD desenat ultimul, contoare `fps` / `frames_skipped`, watermark-uri de stivă citite
  din `uxTaskGetStackHighWaterMark` (UI, mic, ask, cam, thermal), `/api/telemetry`,
  `/api/brightness` (persistat în NVS ca `bright`), `audio_reset()` înainte de fiecare captură.
- `display.c/h`: contrast runtime, `display_power()`, `display_stats()` (pagini scrise).
- `audio.c/h`: DC blocker + `ads_is_speech` în `audio_record`, `audio_reset()` (drenează DMA,
  resetează DC/AGC), `audio_last_level()`, gain/peak getters.
- `ai.cpp`: istoricul conversației și buffer-ele mari în PSRAM; cJSON pe PSRAM; guard-e
  pentru `cJSON_CreateObject()/CreateArray()` (OOM nu mai produce dereference de NULL).
- `webserver.cpp/h`: `/api/telemetry`, `/api/brightness`, câmpuri noi în `/api/status`
  (`fps`, `frames_skipped`, `brightness`, `timer_left_s`, `stack_*`, `mic_level`).
- `index.html`: 8 carduri de telemetrie, card „Sănătate sistem” (bare DRAM/PSRAM/temp/OLED
  + watermark-uri), slider de luminozitate, HUD desenat în previzualizare exact ca pe OLED,
  motor de ochi identic cu `eyes.h` (același `dt`, aceleași clipiri), **zero resurse externe**
  (fonturile Google au fost eliminate — panoul merge din rețeaua locală, fără internet).

## Bug-uri găsite și reparate în runda 2

### CRITIC
1. **`Spring` divergea la cadre lungi** — `ease.h`. Euler explicit cu `k=140, d=16` devine
   instabil la `dt ≥ ~60 ms`, exact ce se întâmplă când TLS blochează task-ul UI: arcul
   „exploda” și ochii săreau în afara ecranului. Acum integratorul folosește sub-pași de
   1/240 s → stabil pentru orice `dt`. Test: `test_ease` („spring clamps long dt”).
2. **DC blocker cu zonă moartă** — `audiodsp.h`. `state += (v-state)>>12` pe intregi se
   oprea la 4096 LSB, deci microfonul păstra un offset constant care intra în poarta de
   voce. Acum estimarea e ținută în Q8 (`>>4`), rezidual < 16 LSB. Test: `test_dsp`.
3. **Soft-clip cu câștig 1.5× și discontinuitate** — `audiodsp.h`. Curba cubică normalizată
   greșit amplifica semnalele mici și crăpa la knee. Acum: zonă liniară până la 3/4 din
   scară, apoi curbă C¹ spre `lim`. Test: `test_dsp` (liniaritate, monotonie, simetrie).

### MEDIU
4. **Mutex NULL în `behavior.cpp`** — dacă `xSemaphoreCreateMutex()` eșua la boot,
   `xSemaphoreTake(NULL)` ducea la panică la primul tick. Toate intrările au acum
   `if (!s_mux) return;`, iar `behavior_tick()` livrează un cadru valid chiar fără mutex.
5. **cJSON fără verificare de alocare** — `ai.cpp` (5 locuri). La OOM, `cJSON_Add*` pe un
   root NULL producea dereference. Acum fiecare root are guard și cleanup pe toate ramurile.
6. **Alocări inconsistente** — `ai.cpp`: `heap_caps_malloc` + `free()` amestecate; acum
   `mem::alloc` / `mem::release` (PSRAM first, fallback DRAM).
7. **`mic_level` lipsea din status** — HUD-ul de pe panou avea nevoie de nivelul brut;
   adăugat în `/api/status` și folosit de previzualizare.
8. **Variabile partajate fără `volatile`** — `fpsNow`, `framesTotal`, `framesSkipped`,
   `timerLeftS` sunt scrise de task-ul UI și citite de httpd.

### MINOR / INOFENSIV
9. Cronometrul HUD mutat pe rândul 0 (la 15 px ochii pot ajunge pe rândul 1 la `surprised`).
10. Iconița de microfon desenată goală + bară de nivel (la 1 bpp un dreptunghi plin arăta
    ca o pată).
11. `dcMic` rămas nefolosit în `audio.c` — șters.
12. Panoul: `renderHealth()` populat și înainte de primul `/api/status`; fără CDN-uri;
    fără intrare automată în DEMO (runda 1) — verificat și de testul „panel stays offline”.
13. `tests/stubs` + `tools/idf_stubs`: adăugate `xTaskGetCurrentTaskHandle`,
    `uxTaskGetStackHighWaterMark`, `heap_caps_realloc`, `MALLOC_CAP_DMA`, `cJSON_Hooks`.

## Teste noi (rulează cu `bash tests/run.sh`)

| Test | Ce demonstrează |
|---|---|
| `test_mem` | PSRAM first + fallback pe DRAM când PSRAM e plină, `PsString`/`PsramAllocator` în containere STL, 2000 de cicluri alloc/free |
| `test_ease` | smooth independent de frame-rate, cubic simetric, Q16 vs float, arc stabil la `dt` absurd, saccade limitate, plic de clipire |
| `test_dsp` | limiter transparent/monoton/simetric, DC blocker fără zonă moartă, AGC, fade, poartă de voce |
| `test_power` | 60/30/15 fps, prag de dimming, contrast monoton, plafon de luminozitate, ceas dat înapoi (NTP) |
| `test_hud` | fiecare iconiță rămâne în banda de sus pentru orice combinație de valori (141 de verificări) |
| `test_motion` | același cadru la 60 fps și 12 fps, toate expresiile desenează, modul compact nu atinge subtitrarea, clipirea se vede |
| `test_telemetry` | JSON valid pentru orice capacitate de buffer (1..200 B), `null` pentru senzor lipsă, fără `nan` |

## Runda 2.1 — CI, curățenie, verificări de documentație

- **Build ESP-IDF pe Pull Request:** workflow-ul rulează acum explicit pe
  `pull_request` către `main`/`master`/`develop` (înainte de codul acesta trigger-ul era
  generic): structură → teste de host → `idf.py build` cu `espressif/idf:v5.4.3` →
  `merge_bin`. Fiecare PR afișează în Actions dacă firmware-ul real compilează și
  linkează curat.
- **ccache între rulări** (`IDF_CCACHE_ENABLE=1`, cache pe `.ccache`): recalc fișierele
  neschimbate, build-ul de PR scade de la ~8-10 min la ~2-3 min.
- **Raport de dimensiune** în sumarul jobului (`idf.py size`: IRAM/DRAM/flash), ca să
  vezi imediat dacă o modificare umflă binarul peste buget.
- **Timeout 45 min** pe build, ca un job blocat să nu consume minutele CI.
- **Curățenie:** șters `deskbot/firmware/idf` (copie veche) și `firmware.yml` din
  rădăcină; `create-zip.sh` și documentația patch-ului indică acum `firmware/idf`;
  workflow-ul eșuează dacă `deskbot/firmware` reapare.
- **Test nou de documentație:** `tests/run.sh` compară rutele `reg("/...")` din
  `webserver.cpp` cu tabelul din `README.md` și eșuează dacă o rută nu e documentată
  (23 de rute verificate). Am completat tabelul cu `/api/config`, `/api/eyes`,
  `/api/cam-flip`, `/api/thermal`, `/api/time`, `/api/reboot`, `/api/ota`, `/api/*`.
- **Audit de stivă la 60 s după boot:** `main.cpp` loghează o singură dată watermark-ul
  fiecărui task (ui, mic, ask, cam, soc) și trage un `ESP_LOGW` dacă unul are sub 1 KB
  liberi — prins în Serial Monitor înainte să devină stack overflow.

### Ce a prins build-ul ESP-IDF din CI (imediat după activare)

Build-ul real pe PR a fost activat și a găsit **două erori de compilare invizibile pe
host**, exact genul de defect pe care un sweep cu stub-uri nu îl vede:

1. **`mem.h:60` — `throw std::bad_alloc()` cu `-fno-exceptions`.** ESP-IDF compilează
   cu excepții dezactivate (`-fno-exceptions`), deci orice `throw` oprește build-ul.
   Acum: `throw` doar când compilatorul chiar are excepții, altfel `abort()` explicit
   (o epuizare de memorie e o condiție fatală, nu una de ignorat în tăcere).
2. **`main.cpp:559/560/614/615` — `void*` → `TaskHandle_t` implicit.** Identificatorii
   de task cameră/thermal sunt `void*` (ca să nu depindă de FreeRTOS în header-e), iar
   în C++ conversia spre `TaskHandle_t` trebuie făcută explicit. Pe host `TaskHandle_t`
   e `void*`, deci trecea; pe Xtensa e `tskTaskControlBlock*` și e eroare.

Ca să nu se mai repete: sweep-ul de sintaxă din `tests/run.sh` compilează acum cu
`-fno-exceptions -fno-rtti`, aceleași flag-uri ca build-ul ESP-IDF.

După reparații, build-ul de PR e **verde**: `idf.py build` + `merge_bin` pe
`espressif/idf:v5.4.3` (4 min, cu ccache), plus `host-tests` și `package-source`.
Dimensiuni raportate de `idf.py size`:

| Secțiune | Bytes |
|---|---|
| Flash Code | 1 231 662 |
| Flash Data | 411 072 |
| **Total imagine** | **1 788 120** (~1,7 MiB, încape lejer în cele două sloturi OTA de 3 MiB) |

## Runda 3 — releases automate și o singură sursă de adevăr

- **Șters `deskbot/phone/`** (ultima rămășiță a copiei vechi). Repo-ul are acum o
  singură sursă de adevăr: `firmware/idf` + `phone/`. Guard-ul din CI verifică
  absența completă a folderului `deskbot/`, iar `README.md`, `AGENTS.md`, `PATCHES.md`,
  `HANDOFF_NEMOTRON.md` și `tools/CHECK.md` au fost actualizate să folosească noile căi.
- **Artifact pe fiecare build verde** (`Actions → run → Artifacts →
  deskbot-esp32s3-idf`, păstrat 90 de zile) cu `deskbot-merged.bin`, `firmware.bin`
  (alias al aplicației), `bootloader.bin`, `partition-table.bin`, `flash_args`,
  `srmodels.bin` (dacă există) și `SHA256SUMS`.
- **Release automat pe tag `v*`**: jobul `release` (permisiuni `contents: write`)
  descarcă artifactul, generează notele din commit-uri și atașează binarele. Fluxul
  complet: `git tag v1.0.0 && git push origin v1.0.0`.
- **Instrucțiuni de scriere** în `README.md`: binar combinat la `0x0`, imagini separate
  (`0x0` bootloader / `0x8000` partition-table / `0x20000` firmware), ESP Web Flasher
  din browser, verificare `sha256sum -c SHA256SUMS`, intrare în modul download cu BOOT.
- **Tabela de partiții din README era greșită** (vorbea de o partiție `factory` la
  `0x10000`, fără `otadata`/`ota_1`). Acum e generată din `partitions.csv`, iar testul
  `docs: partitions.csv matches the README table` eșuează dacă offset-urile sau numele
  diverg (7 partiții verificate).
- `tools/CHECK.md` rescris: trimite la `bash tests/run.sh` și la flag-urile reale de
  compilare, în loc de comenzile vechi cu `deskbot/firmware`.

## Limite cunoscute

- **Nu s-a putut compila cu ESP-IDF și nici rula pe placă** în acest mediu (fără
  toolchain-ul Espressif). Tot ce ține de logică e compilat și testat pe PC cu stub-uri;
  partea de driver (I2S, I2C, camera, TLS) e verificată doar la nivel de sintaxă.
- `deskbot/firmware/idf` (copie veche a arborescenței) și `firmware.yml` din rădăcină
  (workflow duplicat, neexecutat) au fost **șterse**; rămâne o singură arborescență,
  `firmware/idf`, plus workflow-ul activ `.github/workflows/firmware.yml`. CI verifică
  explicit că `deskbot/firmware` nu reapare.

---

# Runda 1 (istoric)

## CRITIC

1. **Senzorul intern de temperatură nu pornea deloc** — `thermal.cpp:37,104`.
   Intervalul cerut driverului era `-10..85 °C`, dar driverul `temperature_sensor`
   din IDF acceptă cel mult 80 °C, deci `temperature_sensor_install()` eșua și
   protecția termică rămânea fără citiri. Acum: interval `-10..80`, erorile de
   install/enable sunt tratate explicit, iar starea termică nu mai raportează
   „rece” când senzorul e mort (păstrează ultima citire bună = fail-safe).
2. **Captura foto eșua la „Ce vezi” / „doar la poză”** — `cam.c`.
   `cam_sensor_standby()` oprea senzorul prin registrul `0x3008`, dar pe OV2640
   registrul nu există, iar `cam_photo()` verifica o variabilă de „sleeping” care
   putea rămâne setată → nu se mai făcea niciodată „trezirea”, iar
   `esp_camera_fb_get()` returna `NULL`. Acum trezirea se face necondiționat
   înainte de captură, se reîncearcă de 3 ori, cadrele care nu sunt JPEG sunt
   respinse, iar `jpg`/`len` sunt garantat `NULL`/`0` pe orice ieșire de eroare.
3. **OTA fără parolă reală** — `webserver.cpp` + `ota_auth.h`.
   Actualizarea de firmware folosea parola hardcodată `schimba-ma` și ignora
   parola panoului. Acum endpoint-ul `/api/ota` cere tokenul real (NVS `webpin`)
   prin header-ul `X-OTA-Token`, compară în timp constant (`ct_equal`), refuză
   OTA dacă parola nu e setată sau e prea scurtă, și serializează update-urile
   concurente cu `std::atomic<bool>::compare_exchange_strong` (al doilea request
   primește 409). Panoul are câmp de parolă pentru OTA.
4. **Timerul suna imediat după reboot** — `main.cpp:795-807`.
   În NVS se salva momentul absolut de expirare (uptime în secunde); după o
   repornire valoarea era deja „trecută”, deci clopoțelul pornea imediat. Acum se
   salvează timpul **rămas** și se recalculează la boot.
5. **Portalul de configurare pornea la prima ratare WiFi** — `main.cpp:860-885`.
   Un router care pornește mai greu arunca robotul în modul AP. Acum sunt 3
   încercări (15 s / 20 s / 25 s) cu pauză de 4 s, 8 s între ele, apoi portal.
6. **„o oră și jumătate” = 30 de minute** — `textutil.h:76-129`, `main.cpp:385-400`.
   Parserul vechi întorcea 30 la orice „jumătate”, indiferent de unitate
   (`*unitSecs = 60`). Acum durata se calculează pe unitatea potrivită
   (5400 s), iar fracțiile („un sfert de oră” = 900 s) nu mai adaugă un număr.
   Parserul a fost mutat într-un singur loc folosit și de TTS.
7. **Ștergerea WiFi declanșată de o întrebare** — `intent.cpp` (nou), `ai.cpp`.
   „cum se șterge wifi-ul?” executa `esp_wifi_restore()`. Clasificarea de
   intenții e acum într-un modul propriu, cu listă de verbe de comandă și
   detectarea întrebărilor; întrebările merg la AI, comenzile se execută.
8. **„ce temperatură e afară” răspundea cu temperatura cipului** — `intent.cpp`.
   `INTENT_TEMP` (SoC) se declanșează doar pentru „cip / intern / ce temperatură
   ai”; întrebările despre vreme merg la AI/meteo.

## MEDIU

9. **Răspunsurile AI erau tăiate la 95 de caractere** — `overlay.h:16`,
   `webserver.h:16`, `main.cpp:localBuf`.
   Bufferul de overlay avea 96 de octeți (`snprintf` scria 95 + `\0`), deci al
   doilea enunț al răspunsului dispărea. Acum `OVL_TEXT_MAX = 256`, subtitrarea
   din panou are 320 de octeți, iar bufferul local din `main.cpp` 192; toate
   copierile sunt limitate cu `snprintf`/`strncpy` pe dimensiunea reală.
10. **Modele AI retrase / autodetecție greșită** — `ai.cpp`.
    Listele de modele s-au mutat în buffere `static char[64/96]` inițializate cu
    valori valide (`openai/gpt-oss-120b`, `llama-3.3-70b-versatile`,
    `qwen/qwen3.8-27b`, `gemini-3.8-flash`,
    `gemini-3.5-flash-lite`), iar autodetecția preferă modelul exact, apoi cea
    mai nouă versiune **stabilă** (nu `-preview`/`-exp`), cu potrivire pe sufix
    (`-flash`, `-flash-lite`) — regula veche confunda `flash-lite` cu `flash`.
    Modelele Vision Groq se caută în lista live, nu după un nume fix.
11. **Overlay: mutex folosit fără verificare** — `overlay.cpp`.
    `xSemaphoreTake(NULL, ...)` dacă `overlay_init()` nu apucase să ruleze.
    Acum fiecare intrare în API verifică mutex-ul; în plus `overlay_pop_current`
    pornea cu `best_prio = 0`, deci un mesaj `OVL_LOW` singur nu era niciodată
    afișat.
12. **Contoare de cereri API non-atomice** — `ai.cpp:141-148`.
    `cSTT/cChat/cVision/cBackup` sunt `std::atomic<int>`; `ai_stats()` face
    `load()`, deci citirea din alt task nu mai poate vedea valori rupte.
13. **`cJSON` folosit fără verificări** — `ai.cpp`, `webserver.cpp`.
    `cJSON_Parse` + `cJSON_GetObjectItem`/`GetArrayItem` sunt verificate înainte
    de `->valuestring`, iar fiecare ramură de ieșire face `cJSON_Delete`.
14. **Sesiune HTTP fără timeout / fără cleanup** — `ai.cpp`, `net.c`.
    Toate cererile HTTPS au timeout și `esp_http_client_cleanup()` pe toate
    ramurile; `net.c` tratează erorile `esp_wifi_*` și nu mai lasă socket-uri
    deschise la eșec.
15. **Panoul intra automat în DEMO** — `index.html` (+ copia din `webserver.cpp`).
    Un timeout de rețea comuta panoul pe valori fictive și trimitea setări
    inventate. Acum DEMO e o alegere explicită a utilizatorului (`S.demo`), iar
    `S.live` blochează salvarea când datele nu vin de la robot.
16. **Portalul: SSID copiat fără limită** — `portal.cpp`.
    `ap.ap.ssid` se completează cu `snprintf` pe `sizeof`, iar `ssid_len` se
    calculează cu `strlen`, nu presupune.
17. **Citirea corpului formularului cu `int` vs `size_t`** — `portal.cpp:141-152`.
    Bucla de `httpd_req_recv` folosea `int got` comparat cu `size_t content_len`
    și ieșea la `HTTPD_SOCK_ERR_TIMEOUT`. Acum `size_t`, cu reîncercare la timeout.
18. **Task-uri create cu stivă prea mică / fără raportare** — `cam.c`, `main.cpp`.
    `xTaskCreatePinnedToCore` verifică `pdPASS` și încearcă o stivă mai mică
    (8192 → 6144) înainte de a loga eroarea; buclele strânse au `vTaskDelay`.
19. **`isnan` necalificat în C++** — `ai.cpp`, `thermal.cpp` (`std::isnan`, `#include <cmath>`).

## MINOR / INOFENSIV

20. `overlay.cpp` — `overlay_clear_low()` nu mai lasă intrări cu `ttl` expirat în coadă.
21. `audio.c` — `i2s_channel_read` primește lungimea limitată la cât încape în buffer.
22. `display.c` — verifică `esp_err_t` la inițializarea I2C și nu mai scrie dacă bus-ul a eșuat.
23. `ota.cpp` — `esp_ota_abort()` pe toate căile de eroare (altfel partiția rămâne „pending”).
24. `config.c` — `nvs_flash_init()` tratat (erase + retry la `NO_FREE_PAGES`/`NEW_VERSION`), fără `ESP_ERROR_CHECK` care să reseteze placa.
25. `.github/workflows/firmware.yml` — `permissions: contents: read`, `concurrency`, job `host-tests`, fișiere noi adăugate în verificarea de structură.
26. `tools/idf_stubs/*` + `tests/stubs/*` — stub-uri ESP-IDF extinse ca să permită verificarea de sintaxă pe PC.

## Ce NU s-a schimbat

- Pinout-ul GPIO și harta hardware (nicio linie de configurare a pinilor nu a fost modificată).
- Arhitectura: aceleași task-uri, aceleași fișiere, plus `intent.cpp/.h` și `ota_auth.h`.
- Tabela de partiții: offset-uri și dimensiuni verificate (aliniate la 4 KB, fără suprapuneri, `nvs → otadata → phy_init → ota_0 → ota_1 → model → storage`, total `0xb20000`).

---

## Istoric patch-uri anterioare

## Ce s-a schimbat
- **Verificare suplimentara, 3 corectii:** (1) timerul foloseste acum secunde pe 32 de biti (o valoare pe 64 de biti nu se citeste atomic pe ESP32, putea porni timerul gresit); (2) poarta de zgomot accepta din nou raspunsuri scurte de tip "da"/"nu" (minim 0,4 s); (3) scurtatura "Hi ESP + liniste" se declanseaza doar cand chiar nu s-a inregistrat nimic, nu cand a fost filtrat zgomot.
- **Fara buton: "Hi ESP" + liniste = comanda offline (nu consuma cereri API).** Spui "Hi ESP" si nu mai spui nimic: dupa fereastra de ascultare (5 s) arata **ora**. Spui din nou "Hi ESP" in liniste in mai putin de 30 s: arata **IP-ul**; a treia oara: iar ora, si tot asa. Daca vorbesti, merge normal prin cloud. Gesturile cu BOOT (2 apasari = ora, 3 = IP) raman pentru cine ajunge la buton.
- **Comenzi offline pe butonul BOOT (nu consuma nicio cerere API):** 1 apasare = te asculta, **2 apasari rapide = ora** (cu animatia clock), **3 apasari = adresa IP**. Apasare lunga 3 s = setup, ca inainte. Motiv: comanda *vocala* "cat e ceasul / arata IP" trebuie mai intai transcrisa de un serviciu din cloud (robotul nu are recunoastere de voce in romana pe placa); abia dupa transcriere se executa local. Doar ghidat de buton sau din panou se evita complet cloud-ul.
- **Rafinari dupa recitirea codului:** timerul nu mai porneste din greseala la "pune o alarma" (fara numar), nici cand doar vorbesti despre timere; "limita" singura nu mai declanseaza raspunsul cu numarul de cereri (trebuie "limita API" / "cate cereri"); sosirea unei persoane nu mai intrerupe o animatie in curs (dar trezeste robotul daca doarme).
- **Pentru urmatorul model/om care continua:** `HANDOFF_NEMOTRON.md` (context, harta fisierelor, ce e verificat/neverificat) si `tools/` (verificari pe PC).
- **Economie de cereri API:** o inregistrare e trimisa la cloud doar daca dureaza peste 0,6 s si are cel putin un fragment clar peste zgomotul de fond (clicuri, tuse, ecou "Hi ESP" nu mai consuma cereri). Cererile sunt numarate pe zi (se salveaza in NVS, se reseteaza la schimbarea zilei). Intreaba-l: **"cate cereri am azi"** / **"cat mai pot"**.
- **Parola optionala pe panou:** in `/config` apare "Parola panou". Utilizator `deskbot`, parola alesa de tine; gol = deschis ca pana acum, `-` = o sterge. OTA si /license raman cum erau. Atentie: daca folosesti panoul din alta origine (pagina `index.html` deschisa din alta parte), browserul nu trimite parola; foloseste atunci `http://deskbot.local`.
- **Barele animatiei `mic`** reactioneaza acum la volumul vocii tale.
- **`gears`** ruleaza in modul de setup (portalul afiseaza intai "WiFi: Deskbot-Setup / 192.168.4.1" 2,5 s, apoi rotitele).
- **Ascultare mai lunga:** asteapta 5 s sa incepi sa vorbesti (era 2,5 s), se opreste dupa 1,5 s de liniste (era 0,7 s) si poate inregistra pana la 12 s (era 8 s). Daca vrei si mai mult: `audio.c` (1500), `main.cpp` (5000), `config.h` (MAX_SECONDS).
- **Modele alese automat la pornire (nou):** dupa ce se conecteaza la WiFi, robotul citeste cheile salvate, intreaba Groq si Gemini ce modele exista (liste live) si le alege pe cele bune: Groq chat `gpt-oss-120b` -> `llama-3.3-70b-versatile` -> `gpt-oss-20b` -> `llama-3.1-8b-instant`, vision `llama-4-scout` (sau maverick / orice `vision`), Gemini cel mai nou `gemini-X-flash` stabil (preferat 2.5). Versiunile "preview" si "latest" sunt ignorate. Daca lista nu poate fi luata, ramane pe valorile sigure. Rezultatul apare in Serial Monitor ("Modele active: ..."). Alegerea ta manuala din panou (`/api/model`) are in continuare prioritate.
- **STT (vocea -> text):** Gemini 2.5 Flash e acum primul (intelege romana mult mai bine decat Whisper); Whisper ramane rezerva. Daca nu ai cheie Gemini, merge ca inainte pe Groq.
- **Nume de modele (corectie)**: schimbarea anterioara a fost gresita. `gemini-3.8-flash`, `gemini-3.5-flash-lite` si `qwen/qwen3.8-27b` exista; `llama-4-scout` e retras de Groq din 17.07.2026, iar Gemini 2.5 e limitat la utilizatorii vechi si nu accepta `thinkingLevel`.
- **19 animatii** (`anim_pack.h`), legate in `main.cpp` de evenimentele robotului (vezi tabelul).
- **Timer vocal:** "pune timer 5 minute", "alarma 30 secunde", "opreste timerul". La final suna clopotelul (max 30 s sau pana vorbesti / apesi BOOT).

## Cand porneste fiecare animatie (deja legat)
| Animatie | Cauza |
|---|---|
| wifi | la pornire cat se conecteaza; apoi ochi fericiti |
| ping | imediat ce aude "Hi ESP" sau apesi BOOT |
| mic | cat te asculta |
| loading | asteapta raspunsul AI mai mult de 0,8 s |
| scan | face poza pentru "ce vezi / citeste" |
| clock | "cat e ceasul" |
| hourglass / alarm | pui un timer / expira timerul |
| heartbeat | "te iubesc", "bravo", "multumesc" |
| stars | "felicitari", "genial", "perfect" |
| idea | "am o idee" |
| music | "canta", "danseaza", "muzica" |
| confetti | "la multi ani", "petrecere" |
| dizzy | 3 erori la rand sau "Limita API atinsa" |
| glitch | WiFi cazut peste 6 s (se opreste cand revine) |
| peek | camera vede ca s-a intors cineva |
| bored / sleep | 4 / 10 minute fara nimeni; se trezeste la miscare, voce sau BOOT; "noapte buna" il culca direct |
| gears | pregatit pentru modul de setup (portalul blocheaza bucla, deci inca nelegat) |

## Verificat / neverificat
- Verificat pe PC: `main.cpp` trece verificarea de sintaxa (C++17, cu antete ESP-IDF inlocuite), la fel ca originalul; animatiile trec testele.
- **Neverificat:** compilarea reala cu ESP-IDF si rularea pe placa. Compileaza pe GitHub/GitLab ca pana acum si trimite-mi eroarea daca apare.

## Ultima verificare (bug hunt)
- Orice mesaj nou pe ecran (raspuns, alerta termica, mesaj din panou) trezeste robotul daca dormea, ca sa il poti citi.
- Apasare lunga BOOT / setup cat doarme: arata animatia cu rotite, nu ecran negru.
- "pune alarma la ora 7" nu mai seteaza un timer gresit; raspunde "Pot doar timer, ex: peste 10 minute."
