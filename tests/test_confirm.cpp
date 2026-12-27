// Host tests for the "Sigur? Spune da" dialog (confirm.h).
//
// This is the only thing standing between a misheard sentence and a wiped
// WiFi credential, so it is tested as a state machine: what counts as a yes,
// what counts as a no, what happens on silence, and above all that a "da"
// arriving after the 10 s window never erases anything.

#include "confirm.h"
#include <cstdio>
#include <cstring>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void test_lifecycle() {
    confirm_reset();
    CHECK(!confirm_pending());
    CHECK(confirm_take("da", 1000) == CONFIRM_IDLE);     // nothing asked: not ours to judge
    CHECK(confirm_tick(1000) == CONFIRM_IDLE);

    confirm_request(CONFIRM_KIND_WIFI_ERASE, 1000);
    CHECK(confirm_pending());
    CHECK(confirm_kind() == CONFIRM_KIND_WIFI_ERASE);
    CHECK(confirm_deadline_ms() == 1000 + CONFIRM_TIMEOUT_MS);

    CHECK(confirm_take("da", 1500) == CONFIRM_YES);
    CHECK(!confirm_pending());                            // one answer, then closed
    CHECK(confirm_take("da", 1600) == CONFIRM_IDLE);
}

static void test_yes_forms() {
    struct { const char *s; bool yes; } cases[] = {
        {"da", true}, {"Da", true}, {"DA", true}, {"Da.", true}, {"dă", true},
        {"da da", true}, {"da, sterge", true}, {"da sterge wifi", true},
        {"da nu", false},            // takes it back
        {"daca zici da", false},     // conditional
        {"ce inseamna da", false},   // a question about the word
        {"poti sa spui da", false},
        {"nu", false}, {"nup", false}, {"sigur", false}, {"ok", false},
        {"", false}, {"   ", false},
    };
    for (auto &c : cases) {
        CHECK(confirm_is_yes(c.s) == c.yes);
    }
}

static void test_no_forms() {
    confirm_reset();
    struct { const char *s; confirm_result_t want; } cases[] = {
        {"nu", CONFIRM_NO}, {"nu, lasa", CONFIRM_NO}, {"anuleaza", CONFIRM_NO},
        {"stop", CONFIRM_NO}, {"renunt", CONFIRM_NO}, {"opreste", CONFIRM_NO},
        {"lasa-ma", CONFIRM_NO},
        {"cat e ceasul", CONFIRM_OTHER},   // a different sentence: cancel, handle it
        {"sigur", CONFIRM_OTHER},
    };
    for (auto &c : cases) {
        confirm_request(CONFIRM_KIND_WIFI_ERASE, 0);
        CHECK(confirm_take(c.s, 100) == c.want);
        CHECK(!confirm_pending());
    }
}

static void test_silence_and_timeout() {
    confirm_reset();
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 0);
    CHECK(confirm_tick(9999) == CONFIRM_WAIT);            // still waiting
    CHECK(confirm_pending());
    CHECK(confirm_tick(10000) == CONFIRM_EXPIRED);        // the window closed
    CHECK(!confirm_pending());
    CHECK(confirm_take("da", 10050) == CONFIRM_IDLE);     // and it cannot be answered

    // a "da" that arrives exactly at the deadline is too late
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 500);
    CHECK(confirm_take("da", 500 + CONFIRM_TIMEOUT_MS) == CONFIRM_EXPIRED);
    CHECK(!confirm_pending());

    // asking again restarts the window
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 0);
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 5000);
    CHECK(confirm_deadline_ms() == 5000 + CONFIRM_TIMEOUT_MS);
    CHECK(confirm_tick(10001) == CONFIRM_WAIT);
}

static void test_empty_answer_keeps_waiting() {
    confirm_reset();
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 0);
    CHECK(confirm_take("", 2000) == CONFIRM_WAIT);        // nothing was heard
    CHECK(confirm_pending());
    CHECK(confirm_take("   ", 2500) == CONFIRM_WAIT);
    CHECK(confirm_pending());
    CHECK(confirm_take("da", 3000) == CONFIRM_YES);
}

static void test_cancel() {
    confirm_reset();
    confirm_request(CONFIRM_KIND_WIFI_ERASE, 0);
    confirm_cancel();
    CHECK(!confirm_pending());
    CHECK(confirm_take("da", 100) == CONFIRM_IDLE);
    CHECK(confirm_kind() == CONFIRM_KIND_NONE);
}

int main() {
    test_lifecycle();
    test_yes_forms();
    test_no_forms();
    test_silence_and_timeout();
    test_empty_answer_keeps_waiting();
    test_cancel();
    printf(fails ? "test_confirm: %d FAILURES\n" : "test_confirm: ALL OK\n", fails);
    return fails ? 1 : 0;
}
