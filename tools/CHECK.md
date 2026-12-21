# Verificari pe PC (fara ESP-IDF)
```bash
# 1) sintaxa cu antete ESP-IDF inlocuite (din radacina proiectului, dupa ce copiezi patch-ul peste el)
cd deskbot/firmware/idf/main && for f in main.cpp ai.cpp webserver.cpp; do g++ -std=c++17 -fsyntax-only -Wall -Wextra -I ../../../../tools/idf_stubs -I . $f; done
# 2) animatiile: compileaza si ruleaza toate cele 19 (scrie cadre in frames.bin), apoi previzualizare
g++ -O1 -std=c++11 -Wall -Wextra -fsanitize=address,undefined -I deskbot/firmware/idf/main -o test_anim tools/test_anim.cpp && ./test_anim frames.bin
python3 tools/make_preview.py frames.bin     # -> preview/anim_pack.gif + anim_sheet.png (are nevoie de numpy + Pillow)
```
Stub-urile acopera `main.cpp`, `ai.cpp` si `webserver.cpp` (scrise din cunoasterea API-ului ESP-IDF, nu din antetele reale, deci prind erori de sintaxa/tipuri, nu diferente de versiune). `audio.c` (driver I2S + esp-sr) si compilarea/linkarea reala se fac doar cu ESP-IDF in CI.
