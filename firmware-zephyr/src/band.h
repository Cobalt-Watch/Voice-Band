/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * What the only button of the band does. Pure logic, tested on the PC
 * (tests/host/test_band.c): main.c gives it the gestures of lib/gesture.c and
 * carries out the effects it returns.
 *
 *   held                       a note, for as long as it is held (one click
 *                              just before changes nothing)
 *   one click                  the band calls the phone
 *   two clicks                 the battery, on the LED
 *   three clicks               nothing here
 *   two clicks, then held      on USB, 5 s: the UF2 bootloader, to update;
 *                              on battery, 8 s: the reset (bond and notes).
 *                              Let go before: nothing.
 *
 * In a session, the clicks belong to the app (EVENT of Cobalt Link).
 */

#ifndef VOICE_BAND_BAND_H
#define VOICE_BAND_BAND_H

#include <stdbool.h>
#include <stdint.h>

#include "gesture.h"

#define BAND_UPDATE_HOLD_MS 5000U
#define BAND_RESET_HOLD_MS  8000U

/* What main.c has to do (bits) */
#define BAND_FX_TAKE_START (1U << 0) /* the microphone runs, nothing kept yet */
#define BAND_FX_TAKE_KEEP  (1U << 1) /* held long enough: it is a note */
#define BAND_FX_TAKE_STOP  (1U << 2) /* released: the note ends */
#define BAND_FX_TAKE_DROP  (1U << 3) /* it was a click */
#define BAND_FX_CALL       (1U << 4)
#define BAND_FX_BATTERY    (1U << 5)
#define BAND_FX_SERVICE    (1U << 6) /* the hold after two clicks began */
#define BAND_FX_CANCEL     (1U << 7) /* and was let go too soon */
#define BAND_FX_UPDATE     (1U << 8)
#define BAND_FX_RESET      (1U << 9)

struct band {
	bool taking;    /* a take runs */
	bool recording; /* and is a note */
	bool service;   /* held after two clicks */
	uint32_t service_at;
};

void band_init(struct band *b);

/* A gesture at `now` (ms); `in_session`: the phone is there */
uint32_t band_gesture(struct band *b, const struct gesture *g, bool in_session, uint32_t now);

/* The take ended by itself: too long, no room left, a fault */
void band_take_ended(struct band *b);

/* At `now`, whether the hold after two clicks lasted long enough */
uint32_t band_tick(struct band *b, bool usb, uint32_t now);

/* How long until band_tick() has something to say: false if never */
bool band_next(const struct band *b, bool usb, uint32_t now, uint32_t *wait);

#endif /* VOICE_BAND_BAND_H */
