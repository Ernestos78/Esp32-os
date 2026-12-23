// SPDX-License-Identifier: GPL-3.0-or-later
#include "intent.h"
#include "textutil.h"
#include <string.h>

static bool starts_with(const char *s, const char *p) {
    return s && p && strncmp(s, p, strlen(p)) == 0;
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
    if (strstr(lower, "ce vezi")) {
        out->text = "Ma uit..."; out->mood = 3; out->vision_mode = 0;
        return INTENT_VISION_SEE;
    }
    if (strstr(lower, "citeste asta")) {
        out->text = "Citesc..."; out->mood = 3; out->vision_mode = 1;
        return INTENT_VISION_READ;
    }
    if (strstr(lower, "numara persoane")) {
        out->text = "Numar..."; out->mood = 3; out->vision_mode = 3;
        return INTENT_VISION_COUNT;
    }
    if (strstr(lower, "verifica piesa")) {
        out->text = "Verific..."; out->mood = 3; out->vision_mode = 2;
        return INTENT_VISION_DEFECT;
    }

    /* ---- small talk / body ---- */
    if (strstr(lower, "ce faci")) {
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
    if (strstr(lower, "fa o pauza") || strstr(lower, "odihneste te")) {
        out->text = "Pauza scurta..."; out->mood = 5; out->param = 30;
        return INTENT_PAUSE;
    }
    if (strstr(lower, "mod noapte")) {
        out->text = "Noapte buna."; out->mood = 6;
        return INTENT_NIGHT;
    }
    if (strstr(lower, "cine esti") || strstr(lower, "ce esti")) {
        out->text = "Sunt Deskbot. Am ochi mari, dar nu am glas."; out->mood = 0;
        return INTENT_WHO_ARE_YOU;
    }

    /* ---- WiFi erase is destructive: only an imperative request may trigger it.
       "cum se sterge wifi-ul?", "ce face reset wifi", "pot sa sterg wifi" are
       informational and must reach the AI instead of wiping the credentials. ---- */
    {
        bool wifiMention = strstr(lower, "wifi") || strstr(lower, "wi fi") || strstr(lower, "retea");
        /* "uita" alone is also the verb in "uita-te la wifi" (look at the wifi), which
           must never wipe the credentials: it only counts when followed by the object
           that is being forgotten. */
        bool eraseVerb   = strstr(lower, "sterge") || strstr(lower, "stergi") || strstr(lower, "sterg") ||
                           strstr(lower, "reset")  || strstr(lower, "reseteaza") ||
                           strstr(lower, "uita wifi") || strstr(lower, "uita parola") ||
                           strstr(lower, "uita datele") || strstr(lower, "uita reteaua") ||
                           strstr(lower, "uita reteaua");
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
        if (wifiMention && eraseVerb && !asksHow && !negated) {
            out->text = "Sterg datele WiFi si repornesc."; out->mood = 7;
            return INTENT_RESET_WIFI;
        }
    }

    /* ---- temperature: "ce temperatura e afara" is weather, not the SoC sensor ---- */
    if (strstr(lower, "temperatur") || strstr(lower, "temp ")) {
        bool asksOutside = strstr(lower, "afara") || strstr(lower, "vreme") || strstr(lower, "meteo") ||
                           strstr(lower, "exterior") || strstr(lower, "grade") || strstr(lower, "prognoz");
        bool asksChip    = strstr(lower, "cip") || strstr(lower, "soc") || strstr(lower, "placa") ||
                           strstr(lower, "procesor") || strstr(lower, "intern") || strstr(lower, "esp") ||
                           strstr(lower, "propriu");
        if (!(asksOutside && !asksChip)) {
            out->mood = 3;
            return INTENT_TEMP;
        }
    }

    if (strstr(lower, "care e ip") || strstr(lower, "ce ip am")) {
        out->mood = 0;
        return INTENT_SHOW_IP;
    }
    return INTENT_NONE;
}
