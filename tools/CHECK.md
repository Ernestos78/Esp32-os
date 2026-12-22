# Verificări pe PC (fără ESP-IDF)

Sursa de adevăr pentru verificări locale este scriptul de teste:

```bash
bash tests/run.sh        # sintaxă + teste unitare + panou + documentație (419 verificări)
```

Ce face, pe scurt:

1. **Sintaxă** — fiecare `*.c` / `*.cpp` din `firmware/idf/main` se compilează cu
   `-Wall -Wextra` și `-fno-exceptions -fno-rtti` (flag-urile reale ale ESP-IDF), cu
   antetele ESP-IDF înlocuite de `tools/idf_stubs` + `tests/stubs`.
2. **Unitare** — `test_mem`, `test_ease`, `test_dsp`, `test_power`, `test_hud`,
   `test_motion`, `test_telemetry` plus testele de logică (`test_logic`,
   `test_overlay`, `test_thermal`, `test_thermal_nosensor`, `test_cam`).
3. **Panou** — `webserver.cpp` trebuie să conțină exact `index.html`, JS-ul trece
   `node --check` și panoul nu are voie să încarce nimic din exterior.
4. **Documentație** — fiecare rută `reg("/...")` și fiecare partiție din
   `partitions.csv` trebuie să apară în `README.md`.

Animatiile (opțional, cere numpy + Pillow):

```bash
g++ -O1 -std=c++17 -fsanitize=address,undefined -I firmware/idf/main \
    -o /tmp/test_anim tools/test_anim.cpp && /tmp/test_anim /tmp/frames.bin
python3 tools/make_preview.py /tmp/frames.bin   # preview/anim_pack.gif + anim_sheet.png
```

Stub-urile sunt scrise din cunoașterea API-ului ESP-IDF, nu din antetele reale, deci
prind erori de sintaxă/tipuri, nu diferențe de versiune. Compilarea și linkarea reală
se fac în CI (jobul `build-idf`, `espressif/idf:v5.4.3`) pe fiecare PR.
