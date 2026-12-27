/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host tests of the only button (src/band.c), through the real gesture machine
 * (lib/gesture.c): what a finger does, and what the band does then.
 */

#include "harness.h"
#include "band.h"

static struct band band;
static struct gesture_state machine;
static uint32_t now;
static uint32_t did; /* every effect since the last look */
static bool session;
static bool usb;

static void start(void)
{
	static const struct gesture_cfg cfg = GESTURE_CFG_V1;

	gesture_init(&machine, &cfg, 1);
	band_init(&band);
	now = 1000;
	did = 0;
	session = false;
	usb = false;
}

/* The button at this level for `ms`, looked at every 10 ms */
static void button(bool down, uint32_t ms)
{
	for (uint32_t t = 0; t < ms; t += 10) {
		struct gesture g[GESTURE_OUT_MAX(1)];
		const size_t n = gesture_update(&machine, down ? 1U : 0U, now, g);

		for (size_t i = 0; i < n; i++) {
			did |= band_gesture(&band, &g[i], session, now);
		}
		did |= band_tick(&band, usb, now);
		now += 10;
	}
}

static uint32_t look(void)
{
	const uint32_t d = did;

	did = 0;
	return d;
}

static void click(void)
{
	button(true, 100);
	button(false, 100);
}

static void held_is_a_note(void)
{
	start();
	button(true, 200);
	CHECK_EQ(look(), BAND_FX_TAKE_START); /* the first words are in */
	button(true, 500);
	CHECK_EQ(look(), BAND_FX_TAKE_KEEP);
	button(true, 5000);
	CHECK_EQ(look(), 0);
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_STOP);
}

static void clicks(void)
{
	start();
	click();
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP | BAND_FX_CALL);
	click();
	click();
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP | BAND_FX_BATTERY);
	click();
	click();
	click();
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP);
}

static void clicks_belong_to_the_app_in_a_session(void)
{
	start();
	session = true;
	click();
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP);
	/* A note is still a note */
	button(true, 1000);
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_KEEP | BAND_FX_TAKE_STOP);
}

static void a_click_then_held_is_still_a_note(void)
{
	start();
	click();
	button(true, 1000);
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_KEEP | BAND_FX_TAKE_STOP);
}

static void two_clicks_then_held(void)
{
	/* On USB: the bootloader after 5 s */
	start();
	usb = true;
	click();
	click();
	button(true, 5000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP | BAND_FX_SERVICE);
	button(true, 1000);
	CHECK_EQ(look(), BAND_FX_UPDATE);
	button(true, 9000);
	button(false, 1000);
	CHECK_EQ(look(), 0);
	/* On battery: the reset after 8 s, never the bootloader */
	start();
	click();
	click();
	button(true, 8000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP | BAND_FX_SERVICE);
	button(true, 1000);
	CHECK_EQ(look(), BAND_FX_RESET);
	/* Let go before: nothing */
	start();
	click();
	click();
	button(true, 7000);
	button(false, 10000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_DROP | BAND_FX_SERVICE | BAND_FX_CANCEL);
}

static void the_longest_note_never_resets(void)
{
	start();
	button(true, 120000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_KEEP);
	band_take_ended(&band); /* 120 s: over by itself */
	button(true, 60000);
	button(false, 1000);
	CHECK_EQ(look(), 0);
	button(true, 1000);
	button(false, 1000);
	CHECK_EQ(look(), BAND_FX_TAKE_START | BAND_FX_TAKE_KEEP | BAND_FX_TAKE_STOP);
}

static void when_to_look_again(void)
{
	uint32_t wait = 0;

	start();
	CHECK(!band_next(&band, false, now, &wait));
	click();
	click();
	button(true, 1000);
	CHECK(band_next(&band, false, now, &wait));
	CHECK_EQ(wait, BAND_RESET_HOLD_MS - (now - band.service_at));
	CHECK(band_next(&band, true, now, &wait));
	CHECK_EQ(wait, BAND_UPDATE_HOLD_MS - (now - band.service_at));
	CHECK(band_next(&band, true, now + 20000, &wait));
	CHECK_EQ(wait, 0);
}

int main(void)
{
	RUN(held_is_a_note);
	RUN(clicks);
	RUN(clicks_belong_to_the_app_in_a_session);
	RUN(a_click_then_held_is_still_a_note);
	RUN(two_clicks_then_held);
	RUN(the_longest_note_never_resets);
	RUN(when_to_look_again);
	return harness_report("band");
}
