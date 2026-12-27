# Deskbot (ESP32-S3 N16R8 · ESP-IDF)

[![firmware](https://github.com/Ernestos78/Esp32-os/actions/workflows/firmware.yml/badge.svg)](https://github.com/Ernestos78/Esp32-os/actions/workflows/firmware.yml)

Robot mic de birou cu ochi expresivi pe OLED, ascultare vocală (**WakeNet „Hi ESP”**), cameră **OV5640** pentru detecție de prezență și viziune AI, **server web permanent** accesibil din rețea (desktop & telefon) și rezervă automată **Groq → Gemini**.

Licență: **GNU GPL v3.0** (`LICENSE`).

---

## Funcționalități principale

- **HUD pe rândul de sus al OLED-ului** (`hud.h`): microfon cu bară de nivel, bare WiFi, cronometru `MM:SS`, termometru de protecție, puncte „gândește” și `Zzz` când nu e nimeni în față. Totul stă în banda de 10 px de deasupra ochilor, testat automat să nu iasă din ecran.
- **Randare adaptivă și dimming automat** (`power.h`): 60 fps când robotul reacționează, 30 fps în repaus, 15 fps somnoros; contrastul OLED scade lin după 20 s de inactivitate și revine instant la orice input (voce, mișcare, atingeri din panou). Plafonul de luminozitate se setează din panou și se salvează în NVS.
- **Mișcare naturală** (`ease.h` + `eyes.h`): interpolare independentă de frame-rate, saccade cu viteză limitată, clipit asimetric cu lanțuri duble/triple, arc dinamic la schimbarea stării și „nod” sincronizat cu vocea.
- **Buget de memorie PSRAM-first** (`mem.h`): istoricul conversației, buffer-ele AI și blocurile audio mari stau în PSRAM (`MALLOC_CAP_SPIRAM`) cu fallback automat pe DRAM; DRAM-ul rămâne pentru TLS, DMA și stive.
- **Monitorizare live în panou**: card „Sănătate sistem” (DRAM, PSRAM, temperatură, contrast, watermark-uri de stivă) și 8 carduri de telemetrie; panoul e 100% offline (fără CDN-uri) și nu mai intră singur în mod DEMO la un timeout.

- **22 de animații pe OLED** (`anim_pack.h`, pe lângă cele 9 expresii): `scan`, `loading`, `wifi`, `heartbeat`, `dizzy`, `glitch`, `sleep`, `stars`, `peek`, `clock`, `alarm`, `mic`, `ping`, `idea`, `music`, `confetti`, `hourglass`, `gears`, `bored`, `rain`, `wave`, `countdown`. Fiecare e desenată complet în 128×64 (testat pe host) și se stinge cu o clipire, nu cu un cadru tăiat.
- **Ochi expresivi OLED 128×64** (`eyes.h`, SSD1306 / SH1106): 9 expresii (`neutral`, `happy`, `sad`, `think`, `angry`, `sleepy`, `love`, `surprised`, `wink`), clipit natural, urmărirea privirii după mișcare, mod compact pentru subtitrări (21 col.), animație de confuzie și indicator de ascultare.
- **Activare microfon I2S configurabilă**:
  - `0` — Wake word **„Hi ESP”** (ESP-SR WakeNet9 stocat în flash)
  - `1` — Buton **BOOT** (scurt pentru ascultare)
  - `2` — Mereu ascult
- **Cameră OV5640 cu moduri de răcire** (`cam.c`): clock `10 MHz` + standby hardware `0x3008` între cadre în modul **Eco** (implicit), **Doar la poză (0°C)** (standby permanent până la captură) sau **Continuu 10 MHz**, fără conflict I2C cu OLED-ul (`I2C_NUM_0` pentru OLED, `PORT1`/SCCB pentru cameră).
- **AI cu fallback automat Groq → Gemini & selector live de modele** (`ai.cpp`):
  - **STT (transcriere vocală)**: Gemini (`gemini-3.8-flash` → `gemini-3.5-flash-lite`, preferat pentru română și pentru economisirea limitei zilnice Groq) → Groq `whisper-large-v3-turbo` (rezervă, sau primul când lipsește cheia Gemini)
  - **Chat**: implicit `openai/gpt-oss-120b` → `gemini-3.8-flash`, sau **orice model** disponibil pe cheile Groq / Gemini încărcat live din Panou (`GET /api/models`, `POST /api/model`, salvat în NVS fără repornire).
  - **Vision**: implicit `qwen/qwen3.8-27b` → `gemini-3.8-flash` (sau model Vision ales manual).
  - Cheile API pot fi schimbate oricând din panoul web `/config` (salvate în NVS; `-` șterge cheia).
- **Comenzi locale rapide** (fără rețea, răspuns în aceeași iterație de UI): `care e IP?`, `cât e ceasul?`, `trezește PC` (Wake-on-LAN), `ce vezi?`, `citește asta`, `pune un cronometru de…`.
- **Server web permanent pe portul 80 (mobile-friendly)** + **mDNS** (`espressif/mdns`):
  - Accesibil în rețeaua WiFi la **`http://<IP-ul-robotului>`** (afișat pe OLED la pornire și la comanda „care e IP?”) sau la **`http://deskbot.local`**.
  - `http://localhost` funcționează doar local pe dispozitivul de pe care deschizi browserul, nu către robot.
  - În lipsa unui WiFi salvat sau dacă ții apăsat **BOOT** 3 secunde, robotul pornește hotspot-ul **`Deskbot-Setup`** la **`http://192.168.4.1`**.

---

## Rute HTTP ale serverului de pe ESP32-S3

| Rută | Metodă | Descriere |
| --- | --- | --- |
| `/` | `GET` | Panou web responsive (previzualizare OLED, expresii, chat AI, selector modele, cameră & moduri răcire) |
| `/config` | `GET` | Configurare WiFi, credențiale panou, chei Groq / Gemini, provider/model AI, mod cameră, microfon, MAC WoL și pini NVS |
| `/save` | `POST` | Salvează setările în NVS și repornește robotul; necesită autentificarea panoului |
| `/api/status` | `GET` | Stare JSON (`ip`, `mdns`, `ssid`, `rssi`, `mood`, `ai_model`, `cam_mode`, heap/PSRAM, uptime) |
| `/api/models` | `GET` | Listează live toate modelele disponibile pe cheile Groq & Gemini salvate |
| `/api/model` | `POST` | Schimbă instant în NVS și RAM provider-ul și modelele Chat / Vision fără repornire |
| `/api/mood` | `POST` | Schimbă expresia ochilor (`{"mood":"happy"}`) |
| `/api/say` | `POST` | Afișează text pe OLED (`{"text":"Salut!","mood":"happy"}`) |
| `/api/chat` | `POST` | Trimite o comandă locală sau întrebare AI (`{"message":"..."}`); răspunde `409` `{"ok":false,"busy":true}` dacă robotul e ocupat (nu suprascrie cererea în curs) |
| `/api/wake` | `POST` | Declanșează ascultarea microfonului |
| `/api/show-ip` | `POST` | Afișează IP-ul și `deskbot.local` pe ecranul OLED |
| `/api/anim` | `POST` | Pornește o animație pe OLED (`{"id":0..21}`) |
| `/api/cam` | `GET` | Captură JPEG live; răspunde `202` până când workerul camerei termină, apoi JPEG |
| `/api/cam-mode` | `POST` | Schimbă modul de putere/răcire cameră (`0` Eco, `1` Doar poză 0°C, `2` Continuu 10MHz) |
| `/api/telemetry` | `GET` | Instantaneu de sănătate în JSON: DRAM/PSRAM (liber, cel mai mare bloc, minim istoric), watermark-urile stivei pentru fiecare task, FPS, cadre sărite, temperatură SoC, pagini OLED scrise, uptime |
| `/api/brightness` | `POST` | Plafon de luminozitate OLED `{"value":0..100}`, persistat în NVS; `100` = auto (dimming adaptiv) |
| `/api/config` | `GET` | Configurarea curentă în JSON (fără secrete: cheile apar mascate) |
| `/api/eyes` | `POST` | Parametrii opticii din panou (`gx`, `gy`, `scale`, `breath`, `blink`, `spark`, `compact`) |
| `/api/cam-flip` | `GET` / `POST` | Citește / setează orientarea camerei (flip V, oglindă H) |
| `/api/thermal` | `GET` | Starea termică: temperatură SoC, prag, dacă camera e permisă și de ce |
| `/api/time` | `POST` | Setează ceasul (`{"epoch":...}`) când NTP nu e disponibil |
| `/api/reboot` | `POST` | Repornește robotul (răspuns trimis înainte de reset) |
| `/api/remote` | `GET` / `POST` | Telecomanda MQTT peste TLS: `GET` întoarce starea (fără parolă, doar `has_pass`), `POST` salvează în NVS host/utilizator/parolă/ID dispozitiv/`enabled` și repornește clientul |
| `/api/ota` | `POST` | Streaming firmware; necesită autentificarea Basic cu utilizatorul și parola salvate pentru panou, plus header `X-OTA-Token` = parola panoului; upload blocat după 20 s fără progres |
| `/api/*` | `OPTIONS` | Răspuns `204` pentru preflight (fără `Access-Control-Allow-Origin: *`) |
| `/license` | `GET` | Notă licență GNU GPL v3.0 |

La prima configurare, portalul `Deskbot-Setup` cere **utilizatorul și parola
panoului**. Credențialele sunt salvate în NVS (`webuser` și `webpin`) și sunt
singurele valori acceptate de panou; nu există utilizator implicit. Dacă
credențialele lipsesc sau sunt invalide, panou rămâne blocat. După prima
configurare, și portalul de setup cere aceleași credențiale înainte de a permite
schimbarea lor. O instalare veche cu doar `webpin` trebuie să introducă ambele
credențiale în setup.

Pentru HTTPS, termină TLS la un reverse proxy și blochează accesul direct HTTP
la dispozitiv. Firmware-ul servește în continuare HTTP pe portul 80; autentificarea
Basic trebuie folosită numai prin conexiune HTTPS.

Toate rutele care schimbă ceva (`POST`) sunt respinse cu `403` dacă `Origin` nu
coincide cu `Host` (protecție CSRF: un site vizitat nu poate porni robotul sau
șterge WiFi-ul). Panoul nu are nevoie de CORS, deci nu se mai trimite
`Access-Control-Allow-Origin: *`.

Împotriva ghicirii credențialelor: după **5 parole OTA greșite în 10 minute**, ruta
`/api/ota` răspunde `429` și se blochează **60 s**; după **8 credențiale de panou
greșite în 10 minute**, rutele protejate răspund `503` timp de **30 s**. Un
succes resetează contoarele (politica e în `ota_auth.h`, testată pe host în
`tests/test_logic.cpp`).

---

## Telecomandă de la distanță (MQTT peste TLS + PWA)

Robotul se conectează **el însuși** (outbound) la un broker MQTT public cu TLS
(`mqtts://host:8883`, certificatele din bundle-ul ESP-IDF, verificare CN pornită),
iar telefonul/PC-ul folosește aplicația instalabilă din `docs/` prin WebSocket
securizat (`wss://host:8884/mqtt`). Nu ai nevoie de PC sau server propriu.

**Oprită implicit.** Se activează din panoul robotului → fila **Remote**
(`GET`/`POST /api/remote`). Datele (host, utilizator, parolă, ID dispozitiv) stau
în NVS; parola nu se mai afișează după salvare (se trimite doar `has_pass`).

### Pași cu HiveMQ Cloud (free tier)

1. Cont pe <https://console.hivemq.cloud> → creează un cluster free.
2. În cluster → **Access Management**: creează un utilizator + parolă (nu folosi
   utilizatorul de admin pentru robot).
3. În panoul robotului (fila **Remote**): host = `abc123.s1.eu.hivemq.cloud`
   (fără schemă/port), utilizatorul și parola create, ID dispozitiv
   (`deskbot-xxxxxx` implicit din MAC sau altul: 3–24 caractere `a-z`, `0-9`, `-`),
   apoi **Salvează & aplică**.
4. Aplicația PWA: deschide-o din GitHub Pages (vezi mai jos) și pune **URL
   WebSocket securizat** `wss://abc123.s1.eu.hivemq.cloud:8884/mqtt`, același
   utilizator, parolă și **același ID dispozitiv**. Datele rămân doar în
   `localStorage`-ul browserului.

### Subiecte și comenzi

- `deskbot/<id>/cmd` — comenzi (JSON plat, max. 384 bytes): `say` (text + mood),
  `mood`, `anim` (`0..21`), `chat` (text), `alarm` (`hour`, `minute`, `daily`),
  `alarm_off`. Fiecare are `id` (1–32 caractere) și `ts` (epoch secunde).
- `deskbot/<id>/state` — stare reținută (`{"online":true}` /
  `{"online":false,"reason":"lost|ai_ram|low_ram|no_wifi|no_time|boot|config|disabled"}`);
  `lost` vine din LWT când legătura cade.
- `deskbot/<id>/resp` — confirmări și răspunsuri (`ok`, `text`, `mood`, `error`).

Reguli de siguranță:

- **Sesiune MQTT curată** (`clean_session=true`), mesajele **reținute pe `cmd`
  sunt ignorate**, comenzile mai vechi (sau mai noi) de **60 s** sunt aruncate,
  ID-urile repetate sunt ignorate (ring de 16), iar traficul e limitat la
  5 comenzi în rafală + 1 la 2 s. Câmpurile necunoscute sunt respinse.
- **Chat-ul de la distanță merge doar la AI** (plus ora, citită local). Nu rulează
  comenzile locale: „șterge WiFi”, „ce vezi” (camera), „restart”, pauză, mod
  noapte, trezire PC, alarmă/timer, setări sau OTA. Testat în
  `tests/test_remote.cpp`.
- **RAM internă prioritară pentru AI**: când o cerere AI pornește sau rulează și
  memoria internă liberă e sub prag (44 KB / 28 KB normal; 68 KB / 48 KB în timpul
  unei cereri AI), MQTT se deconectează și publică starea
  `{"online":false,"reason":"ai_ram"}` (sau `low_ram`). Panoul arată „Deconectat:
  cerere AI prioritară” / „RAM internă redusă”, iar MQTT revine singur după ce
  memoria se eliberează.
- Fără cameră, OTA, ștergere WiFi sau reboot de la distanță.

### Aplicația PWA (`docs/`)

`docs/` e un site static complet (fără CDN, fără scripturi inline, CSP strict cu
`connect-src wss:`), cu client MQTT 3.1.1 propriu peste WebSocket (`mqtt-ws.js`) și
service worker pentru offline. Ca s-o instalezi pe telefon:

1. După merge, în GitHub → **Settings → Pages** alege sursa **Deploy from a
   branch**: branch `main`, folder `/docs`.
2. Deschide `https://<utilizator>.github.io/<repo>/` pe telefon (Chrome/Safari)
   → *Adaugă la ecranul principal* / *Install app*. Merge doar peste HTTPS
   (de aceea GitHub Pages).

### Notă de compilare

`remote.cpp` folosește componenta **`mqtt` inclusă în ESP-IDF 5.4.3** (imaginea din
CI); nu e nevoie de `idf_component.yml`. În ESP-IDF **5.4.5+** `esp-mqtt` a fost
mutat în componenta gestionată `espressif/mqtt` — dacă actualizezi IDF-ul, adaugă
`espressif/mqtt` în `firmware/idf/main/idf_component.yml`.

---

## Pinout implicit (ESP32-S3 N16R8)

| Periferic | Pini GPIO |
| --- | --- |
| OLED I2C (`SSD1306` / `SH1106`) | `SDA = 41`, `SCL = 42` |
| Microfon I2S | `SCK = 1`, `WS = 2`, `SD = 14` |
| Pini `LOW` (masă extra) | `47, 21` |
| Pini `HIGH` (3.3V extra) | `3` |
| Cameră (`XCLK,SIOD,SIOC,D0..D7,VS,HR,PCLK`) | `15,4,5,11,9,8,10,12,18,17,16,6,7,13` |

> Evită pinii rezervați pe ESP32-S3 N16R8: **GPIO 26–37** (Flash / Octal PSRAM), **19–20** (USB nativ) și **43–44** (UART0).

---

## Partiții Flash (16 MB)

Sursa de adevăr: `firmware/idf/partitions.csv` (offset-uri aliniate la 4 KB).

| Partiție | Tip / SubTip | Offset | Dimensiune |
| --- | --- | --- | --- |
| `nvs` | `data / nvs` | `0x9000` | 24 KB |
| `otadata` | `data / ota` | `0xf000` | 8 KB |
| `phy_init` | `data / phy` | `0x11000` | 4 KB |
| `ota_0` | `app / ota_0` | `0x20000` | 3 MB |
| `ota_1` | `app / ota_1` | `0x320000` | 3 MB |
| `model` | `data / spiffs` | `0x620000` | 4 MB |
| `storage` | `data / spiffs` | `0xA20000` | 1 MB |

---

## Compilare și flashing

### Local cu ESP-IDF (5.4.1+)

```bash
cd firmware/idf
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

### Firmware gata compilat (fără ESP-IDF instalat)

Fiecare build verde din CI lasă binarele ca **artifact**, iar un tag `v*` le publică
automat în **GitHub Releases**.

| Sursă | Cum ajungi la fișiere |
|---|---|
| **Artifact** (build pe `main` sau pe orice PR) | GitHub → *Actions* → run-ul dorit → secțiunea **Artifacts** → `deskbot-esp32s3-idf` |
| **Release** (build pe tag) | GitHub → *Releases* → versiunea ta → descarci `deskbot-merged.bin`, `firmware.bin`, `bootloader.bin`, `partition-table.bin`, `SHA256SUMS` |

Conținutul arhivei `deskbot-esp32s3-idf`:

| Fișier | Rol |
|---|---|
| `deskbot-merged.bin` | imagine completă (bootloader + partiții + aplicație), se scrie la `0x0` |
| `firmware.bin` (alias `deskbot.bin`) | aplicația, se scrie la `0x20000` (`ota_0`) |
| `bootloader.bin` | bootloader-ul, la `0x0` |
| `partition-table.bin` | tabela de partiții, la `0x8000` |
| `srmodels.bin` | modelele ESP-SR (WakeNet), doar dacă build-ul le generează |
| `flash_args` | argumentele exacte pentru `esptool` (pentru scrierea pe bucăți) |
| `SHA256SUMS` | sume de control pentru verificare |

#### Varianta 1 — un singur fișier (recomandat)

```bash
pip install esptool
esptool.py --chip esp32s3 --port /dev/ttyACM0 write_flash 0x0 deskbot-merged.bin
```

Windows: `--port COM5`. macOS: `--port /dev/tty.usbmodem1101`.

#### Varianta 2 — imagini separate (utilă dacă vrei să păstrezi NVS-ul/partițiile)

```bash
esptool.py --chip esp32s3 --port /dev/ttyACM0 write_flash \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x20000 firmware.bin
```

Offset-urile corespund tabelei din `firmware/idf/partitions.csv`
(`ota_0 = 0x20000`). Nu scrie `firmware.bin` peste `deskbot-merged.bin`.

#### Varianta 3 — din browser, fără toolchain (ESP Web Flasher)

1. Deschide <https://espressif.github.io/esptool-js/> (Chrome/Edge, WebSerial).
2. **Connect** → alegi placa (`USB JTAG/serial`, 460800 baud).
3. **Add file** → `deskbot-merged.bin`, offset `0x0`.
4. **Program** și aștepți „Done”.

Dacă placa nu apare: ține apăsat **BOOT**, apasă scurt **RESET**, apoi eliberează
**BOOT** (intră în modul download). Verifică descărcarea cu:

```bash
sha256sum -c SHA256SUMS
```

### Publicarea unei versiuni (release automat)

```bash
git tag v1.0.0
git push origin v1.0.0
```

Workflow-ul rulează structura + testele de host + build-ul ESP-IDF; dacă toate trec,
jobul `release` creează automat release-ul `Deskbot v1.0.0` cu binarele atașate și
notele generate din commit-uri.
În plus, fiecare push pe `main` care trece de CI actualizează automat tag-ul și
release-ul **`latest`** cu binarele acelui commit.

### CI/CD automat

- **GitHub Actions** (`.github/workflows/firmware.yml`), pe fiecare PR și pe `main`:
  `verify-structure` → (`host-tests` + `frontend`) → `build-idf`
  (`espressif/idf:v5.4.3`, cu ccache) → artifact cu binarele; pe tag `v*` apare și
  release-ul.
  - `host-tests` rulează `tests/run.sh`: teste unitare pe host, sintaxa tuturor
    surselor, panoul (HTML identic + JS valid), documentația (rutelor și a
    partițiilor), bundle-ul Studio (`data/deskbot_patch.json`) și importul
    serverului Python.
  - `frontend` rulează `npm ci` (cu `package-lock.json` comis, pentru build-uri
    reproductibile), apoi `npm run typecheck`, `npm test` și `npm run build` pentru
    Deskbot Studio (`server.ts` + `src/`).
- Workflow-ul eșuează dacă reapare o copie veche (`deskbot/`,
  `deskbot-esp32s3-idf-patch/`), dacă o rută HTTP nu e documentată în acest
  README, dacă panoul nu mai e identic cu `webserver.cpp` sau dacă
  `data/deskbot_patch.json` nu e regenerat (`python3 tools/build_patch.py`).

---

## Deskbot Studio (aplicația web din repo)

Front-end Vite/React (`src/`) + server Express (`server.ts`), separat de firmware:

```bash
npm install        # sau: bun install
npm run dev        # server pe http://localhost:3000 (cere Node >= 22.18)
```

- Opțional: pune `GEMINI_API_KEY=...` în `.env` ca să meargă chatul/viziunea din
  Studio. Endpoint-urile AI au limită de **20 de cereri / minut / IP**, ca cheia
  să nu se consume aiurea.
- `npm run typecheck` — verifică tipurile; `npm test` — testele de logică;
  `npm run build` — build de producție în `dist/`.
- Panoul embedded (`firmware/idf/main/index.html`) e oglindit octet-cu-octet în
  `panel_html.h`: după orice editare rulează `bash tools/sync-panel.sh`.
- Pachetul servit în „Fișiere/Audit” (`data/deskbot_patch.json`) se regenerează
  din repo cu `python3 tools/build_patch.py` (CI verifică cu `--check`).

---

## Licență

Copyright © 2026 Ernest Bodisteanu.  
Acest proiect este distribuit sub licența **GNU General Public License v3.0 or later** — vezi fișierul `LICENSE` pentru textul complet.
