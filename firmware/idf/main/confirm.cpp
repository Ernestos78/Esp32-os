// SPDX-License-Identifier: GPL-3.0-or-later
#include "confirm.h"
#include "textutil.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string>
#include <vector>
#include <string.h>

/* The prompt is opened from the ask task and expired from the UI task, so the
   three fields are behind the same kind of mutex the rest of the firmware uses
   (a torn read could otherwise lose the question or revive a closed one). */
namespace {
struct State {
    bool pending = false;
    confirm_kind_t kind = CONFIRM_KIND_NONE;
    int64_t deadline = 0;
};
State s;
SemaphoreHandle_t s_mux = nullptr;

void lock() {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    if (s_mux) xSemaphoreTake(s_mux, portMAX_DELAY);
}
void unlock() {
    if (s_mux) xSemaphoreGive(s_mux);
}
}  // namespace

void confirm_init(void) {
    if (!s_mux) s_mux = xSemaphoreCreateMutex();
    lock();
    s.pending = false;
    s.kind = CONFIRM_KIND_NONE;
    s.deadline = 0;
    unlock();
}

static std::vector<std::string> words(const std::string &folded) {
    std::vector<std::string> t;
    for (size_t i = 0; i < folded.size();) {
        size_t j = folded.find(' ', i);
        if (j == std::string::npos) j = folded.size();
        if (j > i) t.push_back(folded.substr(i, j - i));
        i = j + 1;
    }
    return t;
}

void confirm_reset(void) {
    lock();
    s.pending = false;
    s.kind = CONFIRM_KIND_NONE;
    s.deadline = 0;
    unlock();
}

bool confirm_pending(void) {
    lock();
    bool v = s.pending;
    unlock();
    return v;
}

confirm_kind_t confirm_kind(void) {
    lock();
    confirm_kind_t v = s.kind;
    unlock();
    return v;
}

int64_t confirm_deadline_ms(void) {
    lock();
    int64_t v = s.deadline;
    unlock();
    return v;
}

void confirm_request(confirm_kind_t kind, int64_t now_ms) {
    lock();
    s.pending = true;
    s.kind = kind;
    s.deadline = now_ms + CONFIRM_TIMEOUT_MS;
    unlock();
}

void confirm_cancel(void) { confirm_reset(); }

/* A clear "da": the sentence starts with it, says nothing that takes it back,
   and is not itself a conditional or a question about the word ("daca zici
   da", "ce inseamna da"). */
bool confirm_is_yes(const char *text) {
    std::string n = norm_text(text ? text : "");
    if (n.empty()) return false;
    std::vector<std::string> t = words(n);
    if (t.empty() || t[0] != "da") return false;
    for (const auto &w : t) {
        if (w == "nu" || w == "fara" || w == "daca" || w == "ce" || w == "cum" || w == "poti") return false;
    }
    return true;
}

bool confirm_is_no(const char *text) {
    std::string n = norm_text(text ? text : "");
    if (n.empty()) return false;
    std::vector<std::string> t = words(n);
    if (t.empty()) return false;
    static const char *no[] = {"nu", "fara", "anuleaza", "anulez", "stop", "lasa", "renunt", "opreste"};
    for (const char *w : no) {
        if (t[0] == w) return true;
    }
    return false;
}

/* caller holds the lock */
static confirm_result_t close(confirm_result_t r) {
    s.pending = false;
    s.kind = CONFIRM_KIND_NONE;
    s.deadline = 0;
    return r;
}

confirm_result_t confirm_take(const char *text, int64_t now_ms) {
    lock();
    confirm_result_t r;
    if (!s.pending) {
        r = CONFIRM_IDLE;
    } else if (now_ms >= s.deadline) {
        r = close(CONFIRM_EXPIRED);            /* a late "da" never acts */
    } else {
        std::string n = norm_text(text ? text : "");
        if (n.empty()) {
            r = CONFIRM_WAIT;                  /* nothing heard yet: keep asking */
        } else if (confirm_is_yes(n.c_str())) {
            r = close(CONFIRM_YES);
        } else if (confirm_is_no(n.c_str())) {
            r = close(CONFIRM_NO);
        } else {
            r = close(CONFIRM_OTHER);
        }
    }
    unlock();
    return r;
}

confirm_result_t confirm_tick(int64_t now_ms) {
    lock();
    confirm_result_t r;
    if (!s.pending) {
        r = CONFIRM_IDLE;
    } else if (now_ms >= s.deadline) {
        r = close(CONFIRM_EXPIRED);
    } else {
        r = CONFIRM_WAIT;
    }
    unlock();
    return r;
}
