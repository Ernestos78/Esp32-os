// Host tests for pure logic: text helpers, spoken durations, offline intents, OTA auth.
#include "textutil.h"
#include "intent.h"
#include "ota_auth.h"
#include "webguard.h"
#include <cstdio>
#include <cstring>
#include <string>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void test_durations() {
  auto secs = [](const char *s, int *unit = nullptr, int *val = nullptr) {
    return spoken_duration_sec(norm_text(s), unit, val);
  };
  int unit = 0, val = 0;
  // the reported bug: "o ora si jumatate" must be 90 minutes, not 30
  CHECK(secs("pune un timer de o ora si jumatate", &unit, &val) == 5400);
  CHECK(unit == 3600 && val == 1);
  CHECK(secs("o ora si jumatate") == 5400);
  CHECK(secs("pune timer 5 minute") == 300);
  CHECK(secs("alarma 30 secunde") == 30);
  CHECK(secs("o ora") == 3600);
  CHECK(secs("doua ore") == 7200);
  CHECK(secs("un minut") == 60);
  CHECK(secs("jumate de ora") == 1800);
  CHECK(secs("10 minute si jumatate") == 630);
  CHECK(secs("un sfert de ora") == 900);
  CHECK(secs("un ceas") == 3600);                   // "ceas" is an hour, not a minute
  CHECK(secs("o ora si 30 de minute") == 5400);     // mixed hours+minutes
  CHECK(secs("doua ore si 15 minute") == 8100);
  CHECK(secs("o ora si un sfert") == 4500);
  CHECK(secs("pune 5") == 300);                     // bare number still means minutes
  CHECK(secs("pune timer la douazeci si cinci de minute") == 1500);
  CHECK(secs("nouazeci de minute") == 5400);
  CHECK(secs("saptezeci si cinci de secunde") == 75);
  CHECK(secs("pune douazeci si cinci") == 1500);    // bare compound number
  CHECK(secs("unsprezece minute") == 660);
  CHECK(secs("999999999999999999999 minute") == 0); // no int overflow / UB
  CHECK(secs("porneste timerul") == 0);       // nothing numeric: not a duration
  CHECK(secs("pune timer 25 ore") == -1);     // over the 24 h cap
  CHECK(secs("ce faci") == 0);
  // reported bug: a bare number AFTER a unit is the next smaller unit
  CHECK(secs("pune 1 ora 30") == 5400);             // was 3600
  CHECK(secs("pune 2 ore 15") == 8100);             // was 7200
  CHECK(secs("pune un minut 30") == 90);            // was 60
  CHECK(secs("pune 5 minute 30") == 330);           // was 300
  CHECK(secs("pune 1 ora 30 de minute") == 5400);   // explicit unit still wins
  CHECK(secs("pune 90 de secunde") == 90);          // no trailing number: untouched
  CHECK(secs("pune 24 de ore") == 86400);
  CHECK(secs("pune timer de o jumatate de ora") == 1800);   // was 31 min
  CHECK(secs("pune timer trei sferturi de ora") == 2700);   // was 18 min
  CHECK(secs("o ora si trei sferturi") == 6300);
  CHECK(secs("pune timer un sfert") == 900);                // was 15 s
  CHECK(secs("o jumatate de minut") == 30);
  CHECK(secs("5 minute si jumatate") == 330);
  CHECK(secs("cum functioneaza un timer de o data") == 0);  // was 1 min
  CHECK(secs("ce e un timer si un cronometru") == 0);       // was 1 min
}

static void test_wrap_cap() {
  // the subtitle engine paginates 2 lines per page and never reads past 24 lines;
  // a pathological answer must not push more than that out of wrap_lines()
  std::string huge;
  for (int i = 0; i < 400; i++) huge += "cuvantlung ";
  auto lines = wrap_lines(huge, 21);
  CHECK(lines.size() <= 24);
  for (auto &ln : lines) CHECK(ln.size() <= 21);
  // a single long word is split, not dropped
  auto z = wrap_lines("abc", 0);              // degenerate width must not loop forever
  CHECK(!z.empty() && z[0].size() <= 1);
  auto w = wrap_lines(std::string(60, 'x'), 21);
  CHECK(!w.empty());
  CHECK(w[0].size() == 21);
}

static void test_text() {
  CHECK(ascii_fold("ăâîșț") == "aaist");
  CHECK(ascii_fold("\xC3" "a") == "a");      // truncated UTF-8 must not swallow the next byte
  CHECK(norm_text("  Ce   Vezi?! ") == "ce vezi");
  std::vector<std::string> l = wrap_lines("unu doi trei patru cinci sase sapte opt noua zece unsprezece doisprezece", 21);
  CHECK(!l.empty());
  for (auto &s : l) CHECK(s.size() <= 21);
  std::string mood, text;
  parse_mood_reply("[happy] Buna ziua!", mood, text);
  CHECK(mood == "happy" && text == "Buna ziua!");
}

static void test_intents() {
  local_intent_reply_t r{};
  // destructive command: only the imperative form resets the WiFi
  CHECK(intent_classify("sterge wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("reset wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("sterge datele wifi", &r) == INTENT_RESET_WIFI);
  // informational questions must NOT erase anything (they go to the AI)
  CHECK(intent_classify("cum se sterge wifi-ul?", &r) == INTENT_NONE);
  CHECK(intent_classify("ce face reset wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("pot sa sterg wifi din panou?", &r) == INTENT_NONE);
  CHECK(intent_classify("de ce ai sterge wifi", &r) == INTENT_NONE);
  // "uita" is both "forget" and "look": only the forget form may wipe the credentials
  CHECK(intent_classify("uita-te la wifi", &r) == INTENT_ATTENTION);
  CHECK(intent_classify("uita te la reteaua wifi", &r) == INTENT_ATTENTION);   // "look at" wins, never erases
  CHECK(intent_classify("uita wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("uita parola wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("uita datele din retea", &r) == INTENT_RESET_WIFI);
  // the verb must act on the network, not merely share a sentence with it
  CHECK(intent_classify("sterg praful de langa routerul wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("reteaua wifi se reseteaza singura noaptea", &r) == INTENT_NONE);
  CHECK(intent_classify("reseteaza datele wifi", &r) == INTENT_RESET_WIFI);
  // whole words only
  CHECK(intent_classify("ce facilitati are hotelul", &r) == INTENT_NONE);
  CHECK(intent_classify("ce estimare ai pentru drum", &r) == INTENT_NONE);
  CHECK(!has_words(norm_text("ce oras e capitala frantei"), "ce ora"));
  CHECK(!has_words(norm_text("ce iphone sa cumpar"), "ce ip"));
  CHECK(is_sleep_request(norm_text("noapte buna")));
  CHECK(!is_sleep_request(norm_text("de ce adormim noaptea")));
  CHECK(!is_sleep_request(norm_text("cum se spune noapte buna in engleza")));
  // a negated request is never an order to erase the credentials
  CHECK(intent_classify("nu sterge wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("nu vreau sa stergi wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("sa nu stergi reteaua", &r) == INTENT_NONE);
  CHECK(intent_classify("nu iti dau voie sa stergi wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("fara sa stergi wifi", &r) == INTENT_NONE);
  // a long sentence must be classified with its tail too (no 256-byte cut)
  {
    std::string longNo(300, 'a');
    longNo += " nu sterge wifi";
    CHECK(intent_classify(longNo.c_str(), &r) == INTENT_NONE);
    std::string longYes(300, 'a');
    longYes += " sterge wifi";
    CHECK(intent_classify(longYes.c_str(), &r) == INTENT_RESET_WIFI);
  }
  // temperature: weather is handled by the assistant/Open-Meteo layer, the SoC reading only for the chip
  CHECK(intent_classify("ce temperatura e afara", &r) == INTENT_NONE);
  CHECK(intent_classify("cat e temperatura la meteo", &r) == INTENT_NONE);
  CHECK(intent_classify("care e temperatura cipului", &r) == INTENT_TEMP);
  CHECK(intent_classify("temperatura interna", &r) == INTENT_TEMP);
  CHECK(intent_classify("ce temperatura ai", &r) == INTENT_TEMP);
  // room / object temperatures must reach the AI, never report SoC heat as the room
  CHECK(intent_classify("care e temperatura camerei", &r) == INTENT_NONE);
  CHECK(intent_classify("ce temperatura e in camera", &r) == INTENT_NONE);
  CHECK(intent_classify("ce temperatura are apa", &r) == INTENT_NONE);
  CHECK(intent_classify("temperatura", &r) == INTENT_NONE);
  // Wake-on-LAN: affirmative imperative only, never negations or questions
  CHECK(wol_command_request("trezește PC-ul"));
  CHECK(wol_command_request("wake on lan"));
  CHECK(wol_command_request("wol"));
  CHECK(!wol_command_request("nu porneste pc-ul"));
  CHECK(!wol_command_request("nu trezeste pc acum"));
  CHECK(!wol_command_request("cum poti trezi pc-ul")); // question word + no exact phrase
  CHECK(!wol_command_request("cum trezesc pc-ul"));
  // vision intents keep their mode
  r = local_intent_reply_t{};
  CHECK(intent_classify("ce vezi", &r) == INTENT_VISION_SEE && r.vision_mode == 0);
  CHECK(intent_classify("citeste asta", &r) == INTENT_VISION_READ && r.vision_mode == 1);
  CHECK(intent_classify("verifica piesa", &r) == INTENT_VISION_DEFECT && r.vision_mode == 2);
  CHECK(intent_classify("numara persoane", &r) == INTENT_VISION_COUNT && r.vision_mode == 3);
  // destructive / state-changing intents are ORDERS, never questions, wishes or
  // refusals (found in review: "daca sterg wifi pierd parola" wiped the credentials)
  CHECK(intent_classify("daca sterg wifi pierd parola", &r) == INTENT_NONE);
  CHECK(intent_classify("daca sterg wifi", &r) == INTENT_NONE);
  CHECK(intent_classify("as vrea sa sterg wifi maine", &r) == INTENT_NONE);
  CHECK(intent_classify("se sterg datele wifi daca apas", &r) == INTENT_NONE);
  CHECK(intent_classify("daca apas reset wifi se sterg datele", &r) == INTENT_NONE);
  CHECK(intent_classify("sterge datele de wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("te rog sterge wifi", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("sterge setarile retelei", &r) == INTENT_RESET_WIFI);
  CHECK(intent_classify("fa o pauza", &r) == INTENT_PAUSE);
  CHECK(intent_classify("fa o pauza de 10 minute", &r) == INTENT_PAUSE);
  CHECK(intent_classify("nu fa o pauza", &r) == INTENT_NONE);           // was PAUSE
  CHECK(intent_classify("mod noapte", &r) == INTENT_NIGHT);
  CHECK(intent_classify("intra in mod noapte", &r) == INTENT_NIGHT);
  CHECK(intent_classify("ce inseamna mod noapte", &r) == INTENT_NONE);  // was NIGHT
  // "mod noapte" is also a noun: a statement about the state must not flip it
  CHECK(intent_classify("am mod noapte activ", &r) == INTENT_NONE);       // was NIGHT
  CHECK(intent_classify("e mod noapte", &r) == INTENT_NONE);              // was NIGHT
  CHECK(intent_classify("sunt in mod noapte", &r) == INTENT_NONE);        // was NIGHT
  CHECK(intent_classify("pune mod noapte", &r) == INTENT_NIGHT);          // a command prefix
  CHECK(intent_classify("noapte buna", &r) == INTENT_NONE);            // sleep, not night mode

  // the vision phrases are orders, not topics: they must open the sentence
  CHECK(intent_classify("ce vezi acum", &r) == INTENT_VISION_SEE);
  CHECK(intent_classify("Ce vezi?", &r) == INTENT_VISION_SEE);
  CHECK(intent_classify("hei, ce vezi?", &r) == INTENT_VISION_SEE);
  CHECK(intent_classify("de ce vezi asa de bine", &r) == INTENT_NONE);      // was VISION_SEE
  CHECK(intent_classify("nu stiu ce vezi tu", &r) == INTENT_NONE);          // was VISION_SEE
  CHECK(intent_classify("de ce citeste asta mereu", &r) == INTENT_NONE);    // same shape
  CHECK(intent_classify("poti sa citesti asta", &r) == INTENT_NONE);        // question, not order
  CHECK(intent_classify("spune-mi ce vezi", &r) == INTENT_VISION_SEE);      // two call-in words
  CHECK(intent_classify("ce vezi tu?", &r) == INTENT_VISION_SEE);
  CHECK(intent_classify("citește asta", &r) == INTENT_VISION_READ);
  CHECK(intent_classify("numără persoane", &r) == INTENT_VISION_COUNT);
  CHECK(intent_classify("verifică piesa", &r) == INTENT_VISION_DEFECT);
  // normal chat is not hijacked
  CHECK(intent_classify("spune-mi o gluma", &r) == INTENT_NONE);
  CHECK(intent_classify("", &r) == INTENT_NONE);
  CHECK(intent_classify(nullptr, &r) == INTENT_NONE);
}

static void test_ota_auth() {
  CHECK(secure_equals("parola-buna-1", "parola-buna-1"));
  CHECK(!secure_equals("parola-buna-1", "parola-buna-2"));
  CHECK(!secure_equals("parola", "parol"));
  CHECK(!secure_equals(nullptr, "x"));
  CHECK(panel_pin_is_weak("schimba-ma"));
  CHECK(panel_pin_is_weak("1234567"));         // 7 chars
  CHECK(panel_pin_is_weak("deskbot"));
  CHECK(panel_pin_is_weak("password1"));      // common word + digit
  CHECK(panel_pin_is_weak("aaaaaaaa"));       // one repeated character
  CHECK(panel_pin_is_weak("parola-mea-buna")); // common word inside
  CHECK(!panel_pin_is_weak("AltfelDeParola1"));
  CHECK(panel_user_is_valid("deskbot"));
  CHECK(panel_user_is_valid("user.name-1"));
  CHECK(!panel_user_is_valid(""));
  CHECK(!panel_user_is_valid("user:name"));
  CHECK(!panel_user_is_valid("user name"));
  CHECK(!panel_user_is_valid(nullptr));
  CHECK(!panel_user_is_valid(std::string(64, 'a').c_str()));
  CHECK(panel_login_valid("deskbot", "legacy-password"));
  CHECK(!panel_login_valid("deskbot", ""));
  CHECK(panel_credentials_valid("deskbot", "AltfelDeParola1"));
  CHECK(!panel_credentials_valid("deskbot", "password1"));
  CHECK(!panel_credentials_valid("bad:user", "AltfelDeParola1"));
}

static void test_auth_lock() {
  auth_lock_t l;
  CHECK(!auth_lock_active(l, 0));
  // 4 misses do not lock, the 5th inside the window does
  for (int i = 0; i < 4; i++) auth_lock_fail(l, 1000 + i, 5, 600000, 60000);
  CHECK(!auth_lock_active(l, 2000));
  auth_lock_fail(l, 3000, 5, 600000, 60000);
  CHECK(auth_lock_active(l, 4000));
  CHECK(auth_lock_active(l, 62999));           // still locked before 60 s pass
  CHECK(!auth_lock_active(l, 63001));          // lock expires
  // a success resets the policy
  auth_lock_reset(l);
  CHECK(!auth_lock_active(l, 63001));
  // misses outside the window start a fresh count (no carry-over lock)
  auth_lock_t w;
  auth_lock_fail(w, 0, 5, 600000, 60000);
  auth_lock_fail(w, 700000, 5, 600000, 60000);  // >10 min later: count restarts
  CHECK(w.fails == 1);
  CHECK(!auth_lock_active(w, 700001));
  for (int i = 1; i < 5; i++) auth_lock_fail(w, 700000 + i, 5, 600000, 60000);
  CHECK(auth_lock_active(w, 700010));
}

static void test_host_allowed() {
  CHECK(!host_allowed(nullptr));
  CHECK(!host_allowed(""));
  CHECK(!host_allowed("   "));
  CHECK(host_allowed("deskbot"));
  CHECK(host_allowed("deskbot.local"));
  CHECK(host_allowed("deskbot.lan"));
  CHECK(host_allowed("deskbot.home"));
  CHECK(host_allowed("DESKBOT"));          /* case-insensitive */
  CHECK(host_allowed("Deskbot.Local"));
  CHECK(host_allowed("192.168.4.1"));      /* IPv4 without port */
  CHECK(host_allowed("192.168.4.1:80"));   /* port is stripped by strcspn(":") */
  CHECK(host_allowed("0.0.0.0"));
  CHECK(host_allowed("10.0.0.1"));
  CHECK(!host_allowed("evil.com"));        /* foreign hostname */
  CHECK(!host_allowed("localhost"));       /* not in the allowlist */
  CHECK(!host_allowed("deskbot.evil.com"));/* subdomain trick */
  CHECK(!host_allowed("1.2.3"));           /* only two dots */
  CHECK(!host_allowed("1.2.3.4.5"));       /* four dots */
  CHECK(!host_allowed("abc.def.ghi.jkl")); /* not numeric */
  CHECK(host_allowed("999.999.999.999")); /* format passes, value range not checked (by design) */
}

static void test_origin_host_ok() {
  /* No Origin header: curl / esp-tool / same-origin navigation are allowed. */
  CHECK(origin_host_ok(nullptr, "deskbot.local"));
  CHECK(origin_host_ok("", "deskbot.local"));
  /* No Host header with an Origin present: rejected. */
  CHECK(!origin_host_ok("http://deskbot.local", nullptr));
  CHECK(!origin_host_ok("http://deskbot.local", ""));
  /* Matching origin and host. */
  CHECK(origin_host_ok("http://deskbot.local", "deskbot.local"));
  CHECK(origin_host_ok("https://deskbot.local", "deskbot.local"));
  CHECK(origin_host_ok("HTTP://DESKBOT.LOCAL", "deskbot.local"));
  /* :80 normalisation on both sides. */
  CHECK(origin_host_ok("http://deskbot.local:80", "deskbot.local"));
  CHECK(origin_host_ok("http://deskbot.local", "deskbot.local:80"));
  CHECK(origin_host_ok("http://deskbot.local:80", "deskbot.local:80"));
  /* Trailing slashes are ignored. */
  CHECK(origin_host_ok("http://deskbot.local/", "deskbot.local"));
  CHECK(!origin_host_ok("http://deskbot.local", "deskbot.local/"));  /* a Host header never has a slash */
  /* Mismatch: foreign origin. */
  CHECK(!origin_host_ok("http://evil.com", "deskbot.local"));
  CHECK(!origin_host_ok("http://deskbot.local", "evil.com"));
  CHECK(!origin_host_ok("http://192.168.1.42", "deskbot.local"));
  CHECK(!origin_host_ok("https://deskbot.local", "http://deskbot.local"));
  /* Non-HTTP origins (file://, null, about:blank) are rejected. */
  CHECK(!origin_host_ok("file:///etc/passwd", "deskbot.local"));
  CHECK(!origin_host_ok("null", "deskbot.local"));
  CHECK(!origin_host_ok("about:blank", "deskbot.local"));
}

int main() {
  test_durations();
  test_text();
  test_wrap_cap();
  test_intents();
  test_ota_auth();
  test_auth_lock();
  test_host_allowed();
  test_origin_host_ok();
  printf(fails ? "test_logic: %d FAILURES\n" : "test_logic: ALL OK\n", fails);
  return fails ? 1 : 0;
}
