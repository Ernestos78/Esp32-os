> **Arhivă istorică** — înregistrarea unor runde vechi de lucru; nu mai descrie starea curentă a repo-ului. Pentru instrucțiunile actuale vezi `README.md` și `AGENTS.md`.

# Deskbot - predare catre alt model (Nemotron / NIM)

## Cine e utilizatorul si cum vrea sa lucrezi
- Roman, scrie fara diacritice, informal, spune des "te rog". Raspunde-i in romana, scurt, fara jargon inutil.
- Vrea ca robotul sa mearga **fara PC/server**, doar API-uri gratuite. Are un PC slab (Celeron N3060, 2 GB) cu cale cu caractere chirilice care strica build-urile locale, deci **compileaza doar in CI (GitHub Actions / GitLab)** si flasheaza un `merged.bin` din Chrome (esptool-js) la offset `0x0`.
- Cere sa fii onest: **nu spune ca ceva functioneaza pe hardware fara dovada** (Serial Monitor / test real). Fisierele noi se livreaza ca zip.
- NU scrie niciodata in repo parole, chei API sau datele WiFi ale utilizatorului. Parola panoului/robotului e aleasa de el.
- Limita zilnica API conteaza pentru el: nu adauga cereri inutile (Groq Whisper = 100 cereri/zi in planul lui; de aceea STT merge pe Gemini, Groq e rezerva).

## Hardware
ESP32-S3 CAM N16R8 (OV5640, PSRAM octal, flash 16 MB, doua USB-C), microfon INMP441 (I2S), OLED 0,96" 128x64 I2C (SSD1306 sau SH1106), fire de 10 cm. Pini: mic SCK 1, WS 2, SD 14; OLED SDA 41, SCL 42; camera XCLK 15, SDA 4, SCL 5, D0-D7 = 11,9,8,10,12,18,17,16, VSYNC 6, HREF 7, PCLK 13; GPIO47 si 21 = LOW, GPIO3 = HIGH (alimentare/L-R pentru mic). OLED pe I2C port 0, camera pe port 1 (nu amesteca driverele I2C vechi/noi).

## Cod (ESP-IDF 5.4.x, C/C++): `firmware/idf/main/`
| Fisier | Rol |
|---|---|
| `main.cpp` | app_main, bucla UI (25 ms), task microfon, worker AI, comenzi locale, timer, contor cereri, legarea animatiilor la evenimente |
| `anim_pack.h` | 19 animatii full-screen independente de `eyes.h`; `Anim<Gfx>`, evenimente `EV_*`, `animEventFromText()` |
| `eyes.h`, `gfx.h` | motorul de ochi si framebuffer 1-bit (fonturi, primitive) |
| `ai.cpp/.h` | STT Gemini (primul) + Groq Whisper (rezerva), chat Groq->Gemini, vision, **autodetectare modele la boot** (`ai_autodetect`) |
| `audio.c/.h` | I2S, VAD (`audio_record`), wake word WakeNet "Hi ESP", `audio_last_level()` |
| `cam.c`, `thermal.cpp`, `behavior.cpp`, `overlay.cpp`, `ota.cpp` | camera + prezenta, protectie termica, comportament, mesaje cu prioritate, OTA |
| `webserver.cpp`, `index.html` | panou web pe ESP (`deskbot.local`), autentificare cu utilizatorul si parola salvate in NVS (`webuser`, `webpin`) |
| `portal.cpp`, `net.c`, `config.c/.h` | portal de setup "Deskbot-Setup", WiFi/SNTP/mDNS, NVS (namespace `deskbot`) |

Fluxul: wake word / BOOT -> `audio_record` -> poarta `utteranceWorthSending` (>=0,6 s si un bloc clar peste zgomot) -> STT -> comenzi locale (`handleLocalCmd`: ora, IP, WoL, vision, timer, "cate cereri") -> chat -> subtitrare pe OLED. Alte task-uri nu ating afisajul: posteaza `postAnim(EV_*)`, iar bucla UI le reda.

## Verificat vs neverificat
- **Verificat pe PC:** `main.cpp`, `ai.cpp` si `webserver.cpp` trec `g++ -fsyntax-only` cu stub-uri (`tools/idf_stubs`), originalul la fel; `anim_pack.h` trece testele (ASan+UBSan curate), logica alegerii modelelor, parserul de timer si codarea Basic-auth testate separat.
- **NEverificat:** compilarea reala a `ai.cpp`, `webserver.cpp`, `audio.c`; rularea pe placa (camera + mic + WiFi + web simultan), WakeNet pe hardware, apeluri reale Groq/Gemini, fluenta animatiilor pe I2C la 400 kHz. **Primul pas: build in CI si citirea erorilor / a Serial Monitor.**

## Cunoscute / de facut
1. Primul build real: repara erorile de compilare (ai.cpp/webserver.cpp/audio.c nu au fost compilate dupa ultimele modificari).
2. `spokenNumber`: "alarma la ora 7" se citeste gresit ca 7 ore (nu exista ceas absolut pentru alarma).
3. Panoul cu parola nu merge din alta origine (index.html gazduit aiurea): browserul nu trimite credentialele cross-origin.
4. Tailscale (MicroLink, ESP-IDF >= 5.3, beta, ~42 KB stack): dorit de utilizator, abia dupa ce baza e stabila.
5. Alarma/timer nu supravietuieste repornirii (ține doar in RAM).
6. Scurtatura offline: "Hi ESP" + liniste = ora, apoi IP (alternativ gesturi BOOT). Comenzi vocale in romana fara cloud nu exista pe ESP (esp-sr MultiNet recunoaste doar engleza/chineza); deocamdata: gesturi BOOT (2 = ora, 3 = IP) si panoul. Contorul de cereri numara apeluri API din `ai_stats` (aproximativ), nu raspunsurile oficiale ale furnizorilor.

- main.cpp: `subtitleFresh` (setSubtitle) trezeste animatia SLEEP; parser timer refuza "la ora N" (ora fixa) fara "peste".
- anim_pack.h: in SLEEP, EV_SETUP porneste AN_GEARS.
