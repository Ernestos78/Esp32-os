// SPDX-License-Identifier: GPL-3.0-or-later
#include "intent.h"
#include "textutil.h"
#include <string.h>
#include <vector>

static bool starts_with(const char *s, const char *p) {
    return s && p && strncmp(s, p, strlen(p)) == 0;
}

/* True when `phrase` is the sentence's opening words (whole words, not a
   prefix of a longer word). */
static bool starts_with_phrase(const std::string &n, const char *phrase) {
    size_t l = strlen(phrase);
    if (n.size() < l || n.compare(0, l, phrase) != 0) return false;
    return n.size() == l || n[l] == ' ';
}

/* The vision phrases are ORDERS, not topics. "de ce vezi asa de bine" or "nu
   stiu ce vezi tu" merely contain "ce vezi" and used to fire a camera capture
   plus a paid vision request; only an utterance that opens with the order (or
   with one call-in word in front of it) may do that. */
static bool vision_order(const std::string &n, const char *phrase) {
    static const char *lead[] = {"hei", "salut", "buna", "robot", "deskbot", "ok", "si",
                                 "acum", "spune", "mi", "te", "rog", "hai"};
    if (starts_with_phrase(n, phrase)) return true;
    /* up to two call-in words in front ("hei ce vezi", "spune-mi ce vezi").
       "de ce vezi asa de bine" stops at "de", which is not a call-in word. */
    size_t pos = 0;
    for (int skipped = 0; skipped < 2; skipped++) {
        size_t sp = n.find(' ', pos);
        if (sp == std::string::npos) return false;
        std::string w = n.substr(pos, sp - pos);
        bool filler = false;
        for (const char *f : lead) if (w == f) { filler = true; break; }
        if (!filler) return false;
        pos = sp + 1;
        if (starts_with_phrase(n.substr(pos), phrase)) return true;
    }
    return false;
}

/* Token index where `phrase` starts, or -1. Whole words only. */
static int phrase_index(const std::string &n, const char *phrase) {
    size_t pos = 0;
    int idx = 0;
    for (;;) {
        while (pos < n.size() && n[pos] == ' ') pos++;
        if (pos >= n.size()) return -1;
        if (starts_with_phrase(n.substr(pos), phrase)) return idx;
        size_t sp = n.find(' ', pos);
        if (sp == std::string::npos) return -1;
        pos = sp;
        idx++;
    }
}

/* Every word before token `idx` is a command or a call-in word ("intra in mod
   noapte", "pune mod noapte"), not a statement about the state ("am mod noapte
   activ", "sunt in mod noapte"). */
static bool only_command_prefix(const std::string &n, int idx) {
    static const char *ok[] = {"pune", "pun", "intra", "activeaza", "porneste", "seteaza",
                               "treci", "baga", "da", "hai", "in", "pe", "mod", "modul",
                               "acum", "si", "ok", "te", "rog"};
    size_t pos = 0;
    for (int i = 0; i < idx; i++) {
        size_t sp = n.find(' ', pos);
        std::string w = (sp == std::string::npos) ? n.substr(pos) : n.substr(pos, sp - pos);
        bool found = false;
        for (const char *c : ok) if (w == c) { found = true; break; }
        if (!found) return false;
        pos = (sp == std::string::npos) ? n.size() : sp + 1;
    }
    return true;
}

/* A sentence about an action is not an order to perform it: "daca sterg wifi
   pierd parola" (a question about losing the password), "as vrea sa sterg wifi
   maine" (a wish), "nu fa o pauza" (a refusal), "ce inseamna mod noapte" (a
   question about the feature). Every intent that changes state goes through
   this; cosmestics like blinking do not need it. */
static bool conditional_or_question(const std::string &n) {
    static const char *words[] = {"nu", "fara", "daca", "cum", "cand", "poti", "as",
                                  "poate", "trebuie", "ce", "de ce", "ce face",
                                  "ce se intampla", "ce este"};
    for (const char *w : words) if (has_words(n, w)) return true;
    return false;
}

/* The erase verb must act on the network itself ("sterge datele wifi"), not just
   share a sentence with it ("sterg praful de langa routerul wifi"). */
static bool erase_wifi_order(const std::string &folded) {
    static const char *verbs[] = {"sterge", "stergi", "sterg", "reseteaza", "reset", "resetare", "uita"};
    static const char *fill[]  = {"mi", "datele", "date", "setarile", "setari", "parola", "conexiunea",
                                  "de", "la", "din", "toate", "meu", "mea"};
    std::vector<std::string> t;
    for (size_t i = 0; i < folded.size();) {
        size_t j = folded.find(' ', i);
        if (j == std::string::npos) j = folded.size();
        if (j > i) t.push_back(folded.substr(i, j - i));
        i = j + 1;
    }
    auto in = [](const std::string &w, const char *const *list, size_t n) {
        for (size_t k = 0; k < n; k++) if (w == list[k]) return true;
        return false;
    };
    for (size_t i = 0; i < t.size(); i++) {
        if (i > 2) break;                 /* "te rog sterge wifi" yes, a buried verb no */
        if (i + 1 < t.size() && (t[i] == "wifi" || t[i] == "fi") && t[i + 1] == "reset") return true;
        if (!in(t[i], verbs, sizeof verbs / sizeof *verbs)) continue;
        size_t j = i + 1;
        while (j < t.size() && in(t[j], fill, sizeof fill / sizeof *fill)) j++;
        if (j < t.size() && (t[j] == "wifi" || t[j] == "wi" || t[j] == "retea" ||
                             t[j] == "reteaua" || t[j] == "retelei" || t[j] == "retele")) return true;
    }
    return false;
}

local_intent_t intent_classify(const char *msg, local_intent_reply_t *out) {
    if (!out) return INTENT_NONE;
    memset(out, 0, sizeof(*out));

    /* norm_text() already folds accents and lowercases; use the whole string so
       a long sentence can never hide the "nu" that protects a destructive verb
       beyond an arbitrary 256-byte cut. */
    std::string folded = norm_text(msg ? msg : "");
    const char *lower = folded.c_str();

    /* ---- vision (needs the camera) ---- */
    if (vision_order(folded, "ce vezi")) {
        out->text = "Ma uit..."; out->mood = 3; out->vision_mode = 0;
        return INTENT_VISION_SEE;
    }
    if (vision_order(folded, "citeste asta")) {
        out->text = "Citesc..."; out->mood = 3; out->vision_mode = 1;
        return INTENT_VISION_READ;
    }
    if (vision_order(folded, "numara persoane")) {
        out->text = "Numar..."; out->mood = 3; out->vision_mode = 3;
        return INTENT_VISION_COUNT;
    }
    if (vision_order(folded, "verifica piesa")) {
        out->text = "Verific..."; out->mood = 3; out->vision_mode = 2;
        return INTENT_VISION_DEFECT;
    }

    /* ---- small talk / body ---- */
    if (has_words(folded, "ce faci")) {
        out->text = "Ma uit in jur si invat."; out->mood = 3;
        return INTENT_SMALL_TALK;
    }
    if (strstr(lower, "clipeste") || strstr(lower, "clipit")) {
        out->text = "Clipesc."; out->mood = 1;
        return INTENT_BLINK;
    }
    if (strstr(lower, "uita te") || strstr(lower, "uito te") || strstr(lower, "priveste ma")) {
        out->text = "Te privesc."; out->mood = 0;
        return INTENT_ATTENTION;
    }
    if (!conditional_or_question(folded)) {
        int pi = phrase_index(folded, "fa o pauza");
        if (pi < 0) pi = phrase_index(folded, "odihneste te");
        if (pi >= 0 && pi <= 2) {
            out->text = "Pauza scurta..."; out->mood = 5; out->param = 30;
            return INTENT_PAUSE;
        }
        int ni = phrase_index(folded, "mod noapte");
        /* "mod noapte" is also a noun phrase: "am mod noapte activ", "e mod
           noapte", "sunt in mod noapte" describe the state, they do not ask for
           it. Only the phrase alone or behind a command word may switch it on. */
        if (ni >= 0 && ni <= 2 && (ni == 0 || only_command_prefix(folded, ni))) {
            out->text = "Noapte buna."; out->mood = 6;
            return INTENT_NIGHT;
        }
    }
    if (has_words(folded, "cine esti") || has_words(folded, "ce esti")) {
        out->text = "Sunt Deskbot. Am ochi mari, dar nu am glas."; out->mood = 0;
        return INTENT_WHO_ARE_YOU;
    }

    /* ---- WiFi erase is destructive: only an imperative request may trigger it.
       "cum se sterge wifi-ul?", "ce face reset wifi", "pot sa sterg wifi" are
       informational and must reach the AI instead of wiping the credentials. ---- */
    {
        bool wifiMention = strstr(lower, "wifi") || strstr(lower, "wi fi") || strstr(lower, "retea") ||
                           strstr(lower, "retele") || strstr(lower, "retelei");
        /* "uita" alone is also the verb in "uita-te la wifi" (look at the wifi), which
           must never wipe the credentials: it only counts when followed by the object
           that is being forgotten. */
        bool eraseVerb   = erase_wifi_order(folded);
        /* "nu sterge wifi", "nu vreau sa stergi wifi": a negated request is not a
           request. This is the sentence a user says when they are AFRAID of losing
           the credentials, so it must never erase them. */
        bool negated     = strstr(lower, "nu sterge") || strstr(lower, "nu stergi") ||
                           strstr(lower, "nu reset") || strstr(lower, "nu resetez") ||
                           strstr(lower, "sa nu stergi") || strstr(lower, "nu vreau sa sterg") ||
                           strstr(lower, "nu vreau sa reset") || strstr(lower, "fara sa sterg") ||
                           strstr(lower, "nu uita ca nu") ||
                           /* any "nu" near a destructive verb: "nu iti dau voie sa stergi wifi"
                              must stay a refusal even though it does not match a fixed phrase */
                           (strstr(lower, "nu ") && (strstr(lower, "sterg") || strstr(lower, "reset") ||
                                                     strstr(lower, "uita")));
        bool asksHow     = strstr(lower, "cum ") || strstr(lower, "unde ") || strstr(lower, "pot ") ||
                           strstr(lower, "poti ") || strstr(lower, "se poate") || strstr(lower, "trebuie") ||
                           strstr(lower, "de ce") || strstr(lower, "explica") || strstr(lower, "ce face") ||
                           strstr(lower, "ce se intampla") || strstr(lower, "ce este") ||
                           starts_with(lower, "ce ") || starts_with(lower, "care ") || starts_with(lower, "cum ");
        bool conditional = conditional_or_question(folded);
        if (wifiMention && eraseVerb && !asksHow && !negated && !conditional) {
            out->text = "Sterg datele WiFi si repornesc."; out->mood = 7;
            return INTENT_RESET_WIFI;
        }
    }

    /* ---- temperature: report the SoC sensor ONLY when the chip/board itself is
       asked about. Room temperature ("temperatura camerei"), weather, water or a
       device temperature must reach the AI instead of quoting SoC heat. ---- */
    if (strstr(lower, "temperatur") || strstr(lower, "temp ")) {
        bool asksChip = strstr(lower, "cip") || strstr(lower, "soc") || strstr(lower, "placa") ||
                        strstr(lower, "procesor") || strstr(lower, "intern") || strstr(lower, "esp") ||
                        strstr(lower, "propriu") ||
                        has_words(folded, "ce temperatura ai");
        if (asksChip) {
            out->mood = 3;
            return INTENT_TEMP;
        }
    }

    if (has_words(folded, "care e ip") || has_words(folded, "care e ipul") || has_words(folded, "ce ip am")) {
        out->mood = 0;
        return INTENT_SHOW_IP;
    }
    return INTENT_NONE;
}

bool wol_command_request(const char *msg) {
    std::string n = norm_text(msg ? msg : "");
    if (n.empty()) return false;
    /* "nu porneste pc-ul" or "cum trezesc pc-ul?" are not power-on orders. */
    if (has_words(n, "nu") || has_words(n, "fara") || has_words(n, "cum") ||
        has_words(n, "cand") || has_words(n, "de ce") || has_words(n, "poti") || has_words(n, "ce")) return false;
    return has_words(n, "trezeste pc") || has_words(n, "porneste pc") ||
           has_words(n, "wake pc") || has_words(n, "wake on lan") || n == "wol";
}
