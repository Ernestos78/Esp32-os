# Pachet animatii Deskbot - 11 animatii OLED 128x64

Un singur fisier: **`anim_pack.h`**. Nu depinde de `eyes.h` (merge cu al tau si cu al meu), foloseste doar clasa ta `Gfx`
(clear, color, px, line, box, disc, tri). Fara alocari, fara apeluri ESP/Arduino. Fiecare animatie porneste si se termina
din ochii normali, deci taietura catre `Eyes` nu se vede.

## Cum le conectezi (4 linii)
```cpp
#include "anim_pack.h"
Anim<Gfx> anim(gfx);                       // langa Eyes<Gfx> eyes(gfx);

// in bucla de afisare (la fiecare cadru, ex. 25 ms):
anim.tick(millis());                       // la ESP-IDF: esp_timer_get_time()/1000
if (anim.active()) anim.render(); else eyes.render();   // eyes.tick(...) il lasi cum e
// apoi trimiti display_flush / subtitrarea ca pana acum
```
Cand se intampla ceva: `anim.trigger(EV_...)`. Cele care merg in bucla se opresc cu `anim.stop()`.
Test rapid din panou: `anim.start(animIdFromName("stars"))`.

## Cele 11 animatii si cauza fiecareia

| # | Nume | Cum arata | Cand porneste (cauza) | Apel | Durata |
|---|------|-----------|-----------------------|------|--------|
| 1 | `scan` | vizor + fascicul care scaneaza, ochii urmaresc fasciculul | face poza pentru "ce vezi?" / "citeste" | `trigger(EV_VISION)` ... `stop()` cand vine raspunsul | bucla |
| 2 | `loading` | ochii se strang intr-un spinner cu cometa + "..." | asteapta STT/AI mai mult de 0,8 s | `trigger(EV_THINKING)` ... `stop()` | bucla |
| 3 | `wifi` | ochii urca, se umplu arcurile de semnal; conectat = ochi fericiti ^ ^ | pornire / reconectare WiFi | `trigger(EV_WIFI_CONNECTING)`, apoi `trigger(EV_WIFI_OK)` | bucla / 1,6 s |
| 4 | `heartbeat` | linie EKG, apoi o inima care bate | "te iubesc", "bravo", "multumesc" | `trigger(EV_PRAISE)` | 3,4 s |
| 5 | `dizzy` | ochi spirala, cap care se clatina, stelute in jur | 3 erori API la rand sau limita zilnica (HTTP 429) | `trigger(EV_ERROR_REPEAT)` | 2,8 s |
| 6 | `glitch` | ochi taiati in felii, static, un ochi dispare | WiFi cazut / cheie respinsa | `trigger(EV_NET_LOST)` (`a=1` = bucla) | 2 s |
| 7 | `sleep` | ecran de TV vechi care se stinge (ochi -> linie -> punct -> negru), un pixel pulseaza | 10 min fara nimeni / noaptea / "noapte buna" | `trigger(EV_SLEEP)`; trezire: `trigger(EV_WAKE)` (sau `EV_PERSON_ARRIVED`) | se tine pana la trezire |
| 8 | `stars` | ochi-stele care scanteiaza + zambet mare | setari salvate, "felicitari", "genial" | `trigger(EV_SUCCESS)` | 2,6 s |
| 9 | `peek` | se ascunde jos, se uita in stanga-dreapta, se lasa, apoi sare cu "!" | camera vede ca s-a intors cineva dupa pauza | `trigger(EV_PERSON_ARRIVED)` | 3 s |
| 10 | `clock` | ochii devin cifre care intra pe rand, doua puncte care clipesc | "cat e ceasul" | `trigger(EV_TIME, ora, minutul)` | 4,2 s |
| 11 | `alarm` | clopotel care suna, cu linii de vibratie | expira un timer / alarma | `trigger(EV_TIMER)` (`a=1` = bucla) | 3,4 s |

## Din ce spui tu -> eveniment
`animEventFromText(text)` primeste textul **fara diacritice si cu litere mici** (la mine: `lowerAscii(asciiFold(x))`) si da `EV_PRAISE`,
`EV_SUCCESS`, `EV_SLEEP`, `EV_WAKE` sau `EV_TIME`. Exemplu:
```cpp
AnimEvent ev = animEventFromText(textFaraDiacritice.c_str());
if (ev == EV_TIME) anim.trigger(EV_TIME, ora, minutul); else if (ev) anim.trigger(ev);
```
("trezeste pc" NU declanseaza nimic, ca sa nu se incurce cu Wake-on-LAN.)

## Note
- Cat timp `sleep` e activ, orice alt eveniment e ignorat, in afara de `EV_WAKE` si `EV_PERSON_ARRIVED`. Ecranul negru si pixelul care pulseaza protejeaza OLED-ul.
- Daca desenezi subtitrarea/IP-ul dupa `render()`, ea apare si peste animatii (la `clock` si `sleep` mai bine o sari: `if(!anim.active()) subtitrare`).
- Verificat pe PC: se compileaza fara avertismente (C++11), toate cele 11 ruleaza, nu scriu in afara ecranului, evenimentele si ciclul sleep/wake trec testele. **Neprobat pe ecranul tau real**: la 400 kHz I2C, `glitch` si `scan` redeseneaza mult si pot parea mai putin fluide decat ochii normali.
- Previzualizare: `preview/anim_pack.gif` (toate la rand) si `preview/anim_sheet.png`.
