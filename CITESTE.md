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
| syntax sweep | fiecare `*.c` / `*.cpp` din `firmware/idf/main` compilează cu `-Wall -Wextra` |
| panel checks | `webserver.cpp` conține exact `index.html`, iar JavaScript-ul panoului trece `node --check` |

CI: job nou `host-tests` în `.github/workflows/firmware.yml` rulează exact
`tests/run.sh`, deci regresiile se prind înainte de build-ul ESP-IDF.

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
    `meta-llama/llama-4-scout-17b-16e-instruct`, `gemini-2.5-flash`,
    `gemini-2.5-flash-lite`), iar autodetecția preferă modelul exact, apoi cea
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
- **Nume de modele corectate** (cele vechi `gemini-3.8-flash`, `gemini-3.5-flash-lite`, `qwen/qwen3.8-27b` nu cred ca exista): Gemini `gemini-2.5-flash` / `gemini-2.5-flash-lite`, vision Groq `meta-llama/llama-4-scout-17b-16e-instruct`. Chat ramane `openai/gpt-oss-120b`.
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
