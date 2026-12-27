/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * What the only button of the band does, see band.h. Pure C.
 */

#include <string.h>

#include "band.h"

#define SERVICE_CLICKS 2U

void band_init(struct band *b)
{
	memset(b, 0, sizeof(*b));
}

static uint32_t drop(struct band *b)
{
	const uint32_t fx = b->taking ? BAND_FX_TAKE_DROP : 0U;

	b->taking = false;
	b->recording = false;
	return fx;
}

uint32_t band_gesture(struct band *b, const struct gesture *g, bool in_session, uint32_t now)
{
	uint32_t fx = 0;

	switch (g->type) {
	case GESTURE_PRESS:
		/* Record, then cancel if it was a click: the first words are not lost
		 * to the half second of the long press. The next presses of a series
		 * go on with the take of the first. */
		if (g->count == 0 && !b->taking) {
			b->taking = true;
			fx = BAND_FX_TAKE_START;
		}
		return fx;
	case GESTURE_CLICK:
		fx = drop(b);
		if (!in_session && g->count == 1) {
			fx |= BAND_FX_CALL;
		} else if (!in_session && g->count == 2) {
			fx |= BAND_FX_BATTERY;
		}
		return fx;
	case GESTURE_LONG:
		if (g->count >= SERVICE_CLICKS) {
			b->service = true;
			b->service_at = now;
			return drop(b) | BAND_FX_SERVICE;
		}
		if (b->taking) {
			b->recording = true;
			return BAND_FX_TAKE_KEEP;
		}
		return 0;
	case GESTURE_LONG_END:
		if (b->service) {
			b->service = false;
			return BAND_FX_CANCEL;
		}
		if (b->recording) {
			b->taking = false;
			b->recording = false;
			return BAND_FX_TAKE_STOP;
		}
		return 0;
	default:
		return 0; /* chords need two buttons */
	}
}

void band_take_ended(struct band *b)
{
	b->taking = false;
	b->recording = false;
}

static uint32_t hold_ms(bool usb)
{
	return usb ? BAND_UPDATE_HOLD_MS : BAND_RESET_HOLD_MS;
}

uint32_t band_tick(struct band *b, bool usb, uint32_t now)
{
	if (!b->service || now - b->service_at < hold_ms(usb)) {
		return 0;
	}
	b->service = false;
	return usb ? BAND_FX_UPDATE : BAND_FX_RESET;
}

bool band_next(const struct band *b, bool usb, uint32_t now, uint32_t *wait)
{
	const uint32_t held = now - b->service_at;

	if (!b->service) {
		return false;
	}
	*wait = held < hold_ms(usb) ? hold_ms(usb) - held : 0U;
	return true;
}
