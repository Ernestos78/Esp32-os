// SPDX-License-Identifier: GPL-3.0-or-later
// assist.h — pure command parsing for fixed alarms and weather questions.
// No ESP-IDF dependency, so the exact phrases can be tested on the host.
#pragma once
#include <stdint.h>

enum assist_cmd_kind_t {
    ASSIST_NONE = 0,
    ASSIST_ALARM_SET,        /* absolute clock time, daily or once */
    ASSIST_ALARM_CANCEL,     /* disable the scheduled alarm */
    ASSIST_ALARM_QUERY,      /* "la cat e alarma" */
    ASSIST_ALARM_RING_STOP,  /* stop the ringing only */
    ASSIST_WEATHER,          /* Open-Meteo weather for the city in the panel */
};

struct assist_cmd_t {
    assist_cmd_kind_t kind;
    uint8_t hour;
    uint8_t minute;
    bool daily;       /* valid for ASSIST_ALARM_SET */
    bool tomorrow;    /* valid for ASSIST_ALARM_SET: "maine" was said */
    bool temp_only;   /* valid for ASSIST_WEATHER */
    bool bad_time;    /* kind == ASSIST_NONE: an alarm clock had an invalid time
                         (caller must answer an error, not start a timer) */
};

struct fixed_alarm_t {
    bool enabled;
    bool daily;
    uint8_t hour;
    uint8_t minute;
    int32_t last_day;   /* YYYYMMDD when it last fired, 0 = never */
    /* One-shot alarms must ring on one specific day: "alarma maine la 7" said
       at 06:00 used to ring the same morning because only the clock time was
       stored. 0 = "any day", which keeps alarms armed by an older firmware
       working exactly as before. */
    int32_t date_key;   /* YYYYMMDD the one-shot alarm must fire on, 0 = any */
};

/* Classifies Romanian voice/text phrases. Returns ASSIST_NONE for questions,
   negations or sentences that must not start/stop anything. */
assist_cmd_t assist_parse(const char *msg);

/* True for short "stop now" phrases (gata/stop/opreste) and "opreste alarma".
   The caller uses it only while the alarm is ringing. */
bool assist_ring_stop_phrase(const char *msg);

int32_t alarm_day_key(int year, int month, int day);
/* Next calendar day (proleptic Gregorian), pure arithmetic. Adding 86 400 s to
   a time_t is wrong on the night the clocks go back: 25 Oct 2026, 00:30 EEST
   + 24 h is 25 Oct 23:30 EET, so "alarma maine la 7" still targeted that day. */
void alarm_next_date(int year, int month, int day,
                     int *next_year, int *next_month, int *next_day);
/* Day a one-shot alarm must ring on: `today_key` when the clock time is still
   ahead, otherwise `tomorrow_key`. `force_tomorrow` ("maine") always picks
   tomorrow. Pure arithmetic so the rule is testable on the host. */
int32_t fixed_alarm_pick_date(int hour, int minute, int now_hour, int now_minute,
                              int32_t today_key, int32_t tomorrow_key, bool force_tomorrow);
bool fixed_alarm_due(const fixed_alarm_t &alarm, int hour, int minute, int32_t day_key);
/* Daily alarms stay enabled; one-shot alarms disable themselves. */
void fixed_alarm_mark_fired(fixed_alarm_t &alarm, int32_t day_key);

/* Rebuild the alarm after a reboot from the persisted NVS values. Missing or
   out-of-range values (hour 24, minute 60, bad flags) give a disabled alarm. */
fixed_alarm_t fixed_alarm_from_nvs(int32_t on, int32_t hour, int32_t minute,
                                   int32_t daily, int32_t last_day, int32_t date_key);
