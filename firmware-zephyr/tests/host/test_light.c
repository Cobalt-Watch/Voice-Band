/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host tests of the language of the LED (src/light.c).
 */

#include <string.h>

#include "harness.h"
#include "light.h"
#include "link_proto.h"

static struct light_state s;

/* The LED followed as led.c does, from `from` for `ms`: how many times it lit,
 * for how long in all, and the last colour lit */
struct seen {
	uint32_t blinks;
	uint32_t lit_ms;
	struct light_rgb color;
};

static bool is_lit(struct light_rgb c)
{
	return (c.r | c.g | c.b) != 0;
}

static struct seen watch(uint32_t from, uint32_t ms)
{
	struct seen seen = { 0 };
	bool was = false;
	uint32_t t = from;

	while ((uint32_t)(t - from) < ms) {
		uint32_t next;
		const struct light_rgb c = light_frame(&s, t, &next);
		const uint32_t left = ms - (uint32_t)(t - from);

		CHECK(next > 0);
		if (next > left) {
			next = left;
		}
		if (is_lit(c)) {
			seen.blinks += was ? 0U : 1U;
			seen.lit_ms += next;
			seen.color = c;
		}
		was = is_lit(c);
		t += next;
	}
	return seen;
}

static void dark_at_rest(void)
{
	uint32_t next;

	light_init(&s);
	CHECK(!is_lit(light_frame(&s, 5, &next)));
	CHECK(next == LIGHT_NO_CHANGE); /* no wake-up at all */
	light_say(&s, LIGHT_SAYS_KEPT, 10);
	(void)watch(10, 5000);
	(void)light_frame(&s, 5010, &next);
	CHECK(next == LIGHT_NO_CHANGE);
}

static void every_message_has_its_look(void)
{
	static const struct {
		enum light_says what;
		uint32_t blinks;
		uint32_t lit_ms;
	} looks[] = {
		{ LIGHT_SAYS_KEPT, 1, 80 },
		{ LIGHT_SAYS_UNDERSTOOD, 1, 600 },
		{ LIGHT_SAYS_NOT_UNDERSTOOD, 2, 400 },
		{ LIGHT_SAYS_NOT_RECORDED, 4, 240 },
		{ LIGHT_SAYS_PAIRED, 3, 450 },
		{ LIGHT_SAYS_PAIRING_FAILED, 3, 450 },
		{ LIGHT_SAYS_LOW, 1, 300 },
	};

	for (size_t i = 0; i < sizeof(looks) / sizeof(looks[0]); i++) {
		struct seen seen;

		light_init(&s);
		light_say(&s, looks[i].what, 0xffffff00U); /* across the wrap too */
		seen = watch(0xffffff00U, 5000);
		CHECK_EQ(seen.blinks, looks[i].blinks);
		CHECK_EQ(seen.lit_ms, looks[i].lit_ms);
	}
}

static void messages_wait_for_each_other(void)
{
	struct seen seen;

	light_init(&s);
	light_say(&s, LIGHT_SAYS_KEPT, 0);
	light_say(&s, LIGHT_SAYS_LOW, 0);
	seen = watch(0, 5000);
	CHECK_EQ(seen.blinks, 2);
	CHECK_EQ(seen.lit_ms, 380);
	CHECK_EQ(seen.color.g, 80); /* amber last */
	/* More than the queue holds: the first ones stay */
	for (int i = 0; i < 9; i++) {
		light_say(&s, LIGHT_SAYS_KEPT, 10000);
	}
	seen = watch(10000, 20000);
	CHECK_EQ(seen.blinks, LIGHT_QUEUE);
}

static void the_battery_in_quarters(void)
{
	static const struct {
		uint8_t percent;
		uint32_t blinks;
	} looks[] = { { 0, 1 }, { 24, 1 }, { 25, 2 }, { 49, 2 }, { 50, 3 }, { 75, 4 }, { 100, 4 } };

	for (size_t i = 0; i < sizeof(looks) / sizeof(looks[0]); i++) {
		struct seen seen;

		light_init(&s);
		light_battery(&s, looks[i].percent, 0);
		seen = watch(0, 5000);
		CHECK_EQ(seen.blinks, looks[i].blinks);
		CHECK_EQ(seen.color.r > 0, looks[i].percent < 50);
	}
}

static void states(void)
{
	uint32_t next;
	struct light_rgb c;
	struct seen seen;

	light_init(&s);
	light_set(&s, LIGHT_CHARGING, true, 0);
	c = light_frame(&s, 0, &next);
	CHECK(c.r > 0 && c.r <= 64);
	/* Recording wins over charging, a message over both */
	light_set(&s, LIGHT_RECORDING, true, 100);
	seen = watch(100, 5000);
	CHECK_EQ(seen.blinks, 10);
	CHECK_EQ(seen.lit_ms, 1000);
	CHECK_EQ(seen.color.r, 255);
	light_say(&s, LIGHT_SAYS_UNDERSTOOD, 5100);
	c = light_frame(&s, 5100, &next);
	CHECK_EQ(c.g, 255);
	(void)watch(5100, 900);
	light_set(&s, LIGHT_RECORDING, false, 6000);
	c = light_frame(&s, 6000, &next);
	CHECK(c.r > 0 && c.r <= 64);
	/* Set again, a state does not start again */
	light_set(&s, LIGHT_CHARGING, true, 6000);
	CHECK_EQ(s.since[LIGHT_CHARGING], 0);
	light_set(&s, LIGHT_CHARGING, false, 6000);
	CHECK(!is_lit(light_frame(&s, 6001, &next)));
	/* Charged: steady, no wake-up */
	light_set(&s, LIGHT_CHARGED, true, 7000);
	CHECK(is_lit(light_frame(&s, 7000, &next)));
	CHECK(next == LIGHT_NO_CHANGE);
}

static void the_light_of_the_app(void)
{
	static const uint8_t blue[4] = { LINK_LIGHT_STEADY, 0, 0, 200 };
	static const uint8_t black[4] = { LINK_LIGHT_STEADY, 0, 0, 0 };
	static const uint8_t rainbow[4] = { LINK_LIGHT_RAINBOW, 0, 0, 0 };
	static const uint8_t unknown[4] = { 9, 1, 1, 1 };
	struct light_style style;
	struct seen seen;
	uint8_t back[4];

	CHECK(!light_style_parse(black, 4, &style));
	CHECK(!light_style_parse(unknown, 4, &style));
	CHECK(!light_style_parse(blue, 3, &style));
	CHECK(light_style_parse(rainbow, 4, &style));
	CHECK(light_style_parse(blue, 4, &style));
	CHECK_EQ(light_style_put(&style, back, 4), 4);
	CHECK(memcmp(back, blue, 4) == 0);
	light_init(&s);
	light_show(&s, &style, 0);
	seen = watch(0, 5000);
	CHECK_EQ(seen.lit_ms, LIGHT_SHOW_MS);
	CHECK_EQ(seen.color.b, 200);
}

int main(void)
{
	RUN(dark_at_rest);
	RUN(every_message_has_its_look);
	RUN(messages_wait_for_each_other);
	RUN(the_battery_in_quarters);
	RUN(states);
	RUN(the_light_of_the_app);
	return harness_report("light");
}
