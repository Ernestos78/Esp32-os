// SPDX-License-Identifier: GPL-3.0-or-later
// confirm.h — the "Sigur? Spune da" step in front of a destructive order.
//
// The WiFi erase used to be one sentence away, and a misheard or misclassified
// phrase wiped the credentials. Now the robot asks, waits CONFIRM_TIMEOUT_MS,
// and only a clear "da" performs the action; any other answer cancels it, and so
// does silence.
//
// The whole decision is pure (no FreeRTOS, no clock of its own: the caller passes
// now_ms), so the dialog can be driven by the host tests exactly as the firmware
// drives it.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CONFIRM_TIMEOUT_MS 10000
#define CONFIRM_ASK_TEXT   "Sigur? Spune da"

typedef enum {
    CONFIRM_KIND_NONE = 0,
    CONFIRM_KIND_WIFI_ERASE
} confirm_kind_t;

typedef enum {
    CONFIRM_IDLE = 0,   /* nothing was pending: the answer is not ours to judge */
    CONFIRM_WAIT,       /* pending, no decision yet (also: empty answer) */
    CONFIRM_YES,        /* a clear "da" — the caller performs the action */
    CONFIRM_NO,         /* an explicit refusal — cancelled, say so */
    CONFIRM_OTHER,      /* some other sentence — cancelled, handle it normally */
    CONFIRM_EXPIRED     /* nobody answered in time — cancelled */
} confirm_result_t;

void confirm_init(void);                                    /* call once at boot */
void confirm_reset(void);                                   /* also for tests */
bool confirm_pending(void);
confirm_kind_t confirm_kind(void);
int64_t confirm_deadline_ms(void);
/* Open the prompt; asking again restarts the window. */
void confirm_request(confirm_kind_t kind, int64_t now_ms);
void confirm_cancel(void);
/* Feed a recognised utterance. Decides and closes the prompt on YES/NO/OTHER/
   EXPIRED; an empty answer leaves it open. A "da" that arrives after the
   deadline is CONFIRM_EXPIRED, never CONFIRM_YES. */
confirm_result_t confirm_take(const char *text, int64_t now_ms);
/* Timeout check for when no utterance arrived. */
confirm_result_t confirm_tick(int64_t now_ms);
/* True only for an unambiguous yes ("da", "da da", "da, sterge"), folded and
   whole-word; "da nu" and "daca zici da" are not. */
bool confirm_is_yes(const char *text);
bool confirm_is_no(const char *text);

#ifdef __cplusplus
}
#endif
