# Patch peste deskbot-esp32s3-full.zip (copiezi peste fisierele cu acelasi nume)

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
- **Modele alese automat la pornire:** dupa ce se conecteaza la WiFi, robotul citeste cheile salvate, intreaba Groq si Gemini ce modele exista (liste live) si le alege: Groq chat `gpt-oss-120b` -> `gpt-oss-20b`, vision `qwen/qwen3.8-27b`; Gemini principal `gemini-3.5-flash-lite` (cea mai mare cota gratuita), rezerva `gemini-3.8-flash`. Daca lista nu poate fi luata, ramane pe aceste valori. Rezultatul apare in Serial Monitor ("Modele active: ..."). Alegerea ta manuala din panou are in continuare prioritate; daca modelul ales a fost retras, se trece singur pe lantul implicit.
- **STT (vocea -> text):** Gemini 3.5 Flash-Lite e primul (intelege romana mult mai bine decat Whisper); Gemini 3.8 Flash si apoi Whisper raman rezerve.
- **Modele retrase in 2026 (de ce s-au schimbat numele):** Groq a oprit `llama-4-scout`, `llama-3.3-70b`, `llama-3.1-8b`; Gemini 2.5 e disponibil doar celor care il foloseau deja. Verificat in documentatia Groq / Google, decembrie 2026.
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

## Vanatoare de bug-uri (decembrie 2026)
Reparate in `firmware/idf` (testate pe PC, **nu pe placa**):
- **Senzorul de temperatura nu pornea niciodata** (interval invalid), deci protectia termica era moarta. Acum functioneaza; daca se incinge, camera se poate opri temporar ("Prea cald pentru camera.").
- **"Ce vezi" si modul "doar la poza" esuau:** senzorul era pus inapoi in standby in timp ce se stabiliza.
- **Modul continuu** se bloca definitiv dupa 5 minute; acum face o pauza de 1 minut si reporneste.
- **Timer:** dupa repornire suna un timer fantoma; acum supravietuieste repornirii (ora reala). Durate corecte: "o ora si jumatate", "douazeci si cinci de minute".
- **WiFi:** o singura incercare esuata la pornire deschidea portalul de setup.
- **Comenzi:** potrivire pe cuvinte intregi ("ce oras" nu mai da ora, "ce temperatura e afara" merge la AI, "cum sterg wifi-ul" nu mai sterge reteaua).
- **Raspunsurile lungi** nu mai sunt taiate la 95 de caractere. "mod noapte" nu mai e intrerupt de miscare sau de o intrebare.
- **Panou:** un singur raspuns lent nu-l mai trece in DEMO; se reconecteaza singur; nu mai poate salva valorile demo peste setarile reale; OTA cere `deskbot.bin`, nu `merged.bin`.

