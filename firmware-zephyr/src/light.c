/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The language of the LED, see light.h. Pure C. The effects of the app
 * (key 0x05) are those of the CB-91AI watch.
 */

#include <string.h>

#include "light.h"
#include "link_proto.h"
#include "lipo.h"

#define RED   { 255, 0, 0 }
#define GREEN { 0, 255, 0 }
#define BLUE  { 0, 0, 255 }
#define WHITE { 255, 255, 255 }
#define AMBER { 255, 80, 0 }

static const struct light_rgb dark = { 0, 0, 0 };

static const struct light_blink sayings[] = {
	[LIGHT_SAYS_KEPT] = { BLUE, 80, 0, 1 },
	[LIGHT_SAYS_CALLING] = { BLUE, 80, 0, 1 },
	[LIGHT_SAYS_UNDERSTOOD] = { GREEN, 600, 0, 1 },
	[LIGHT_SAYS_NOT_UNDERSTOOD] = { RED, 200, 200, 2 },
	[LIGHT_SAYS_NOT_RECORDED] = { RED, 60, 80, 4 },
	[LIGHT_SAYS_PAIRED] = { GREEN, 150, 150, 3 },
	[LIGHT_SAYS_PAIRING_FAILED] = { RED, 150, 150, 3 },
	[LIGHT_SAYS_LOW] = { AMBER, 300, 0, 1 },
	[LIGHT_SAYS_HELLO] = { WHITE, 100, 0, 1 },
};

/* Between two messages in a row */
#define GAP_MS 250U

void light_init(struct light_state *s)
{
	static const struct light_style style = LIGHT_STYLE_DEFAULT;

	memset(s, 0, sizeof(*s));
	s->style = style;
}

bool light_style_parse(const uint8_t *value, size_t len, struct light_style *out)
{
	if (len < 4 || value[0] > LINK_LIGHT_RAINBOW) {
		return false;
	}
	/* A light that does not light is a mistake of the app */
	if (value[0] != LINK_LIGHT_RAINBOW && (value[1] | value[2] | value[3]) == 0) {
		return false;
	}
	out->effect = value[0];
	out->color.r = value[1];
	out->color.g = value[2];
	out->color.b = value[3];
	return true;
}

size_t light_style_put(const struct light_style *style, uint8_t *out, size_t room)
{
	if (room < 4) {
		return 0;
	}
	out[0] = style->effect;
	out[1] = style->color.r;
	out[2] = style->color.g;
	out[3] = style->color.b;
	return 4;
}

static struct light_rgb scaled(struct light_rgb c, uint32_t level)
{
	const struct light_rgb out = {
		(uint8_t)(c.r * level / 255U),
		(uint8_t)(c.g * level / 255U),
		(uint8_t)(c.b * level / 255U),
	};

	return out;
}

/* From `peak` down to a fifth of it and up again, squared for the eye */
static struct light_rgb breath(struct light_rgb c, uint32_t t, uint32_t peak)
{
	const uint32_t p = t % LIGHT_BREATHE_MS;
	const uint32_t half = LIGHT_BREATHE_MS / 2U;
	const uint32_t lin = p < half ? half - p : p - half;
	const uint32_t level = 51U + 204U * lin / half;

	return scaled(c, level * level / 255U * peak / 255U);
}

static struct light_rgb wheel(uint32_t t)
{
	const uint32_t h = (t % LIGHT_RAINBOW_MS) * 1536U / LIGHT_RAINBOW_MS;
	const uint8_t f = (uint8_t)(h % 256U);
	const uint8_t g = (uint8_t)(255U - f);

	switch (h / 256U) {
	case 0:
		return (struct light_rgb){ 255, f, 0 };
	case 1:
		return (struct light_rgb){ g, 255, 0 };
	case 2:
		return (struct light_rgb){ 0, 255, f };
	case 3:
		return (struct light_rgb){ 0, g, 255 };
	case 4:
		return (struct light_rgb){ f, 0, 255 };
	default:
		return (struct light_rgb){ 255, 0, g };
	}
}

/* `on` of `on + off`, and when it changes */
static struct light_rgb blink(struct light_rgb c, uint32_t t, uint32_t on, uint32_t off,
			      uint32_t *next)
{
	const uint32_t p = t % (on + off);

	*next = p < on ? on - p : on + off - p;
	return p < on ? c : dark;
}

static struct light_rgb effect(const struct light_style *style, uint32_t t, uint32_t *next)
{
	switch (style->effect) {
	case LINK_LIGHT_BREATHE:
		*next = LIGHT_STEP_MS;
		return breath(style->color, t, 255);
	case LINK_LIGHT_BLINK:
		return blink(style->color, t, LIGHT_BLINK_MS, LIGHT_BLINK_MS, next);
	case LINK_LIGHT_RAINBOW:
		*next = LIGHT_STEP_MS;
		return wheel(t);
	default:
		*next = LIGHT_NO_CHANGE;
		return style->color;
	}
}

static struct light_rgb state_color(enum light_layer layer, uint32_t t, uint32_t *next)
{
	static const struct light_rgb red = RED, green = GREEN, blue = BLUE, white = WHITE,
				      amber = AMBER;

	switch (layer) {
	case LIGHT_SERVICE:
		return blink(white, t, 80, 80, next);
	case LIGHT_RECORDING:
		return blink(red, t, 100, 400, next);
	case LIGHT_WAITING:
		*next = LIGHT_STEP_MS;
		return breath(blue, t, 128);
	case LIGHT_PAIRING:
		*next = LIGHT_STEP_MS;
		return breath(white, t, 96);
	case LIGHT_CHARGING:
		*next = LIGHT_STEP_MS;
		return breath(amber, t, 64);
	default: /* LIGHT_CHARGED */
		*next = LIGHT_NO_CHANGE;
		return scaled(green, 12);
	}
}

static void queue(struct light_state *s, const struct light_blink *b, uint32_t now)
{
	if (s->queued == LIGHT_QUEUE) {
		return; /* four messages wait already: the older ones matter more */
	}
	if (s->queued == 0) {
		s->queue_since = now;
	}
	s->queue[s->queued++] = *b;
}

void light_say(struct light_state *s, enum light_says what, uint32_t now)
{
	queue(s, &sayings[what], now);
}

void light_battery(struct light_state *s, uint8_t percent, uint32_t now)
{
	static const struct light_rgb red = RED, green = GREEN, amber = AMBER;
	const struct light_blink b = {
		.color = percent <= LIPO_LOW_PERCENT ? red : percent < 50U ? amber : green,
		.on_ms = 200,
		.off_ms = 200,
		.count = (uint8_t)(percent >= 75U ? 4U : percent / 25U + 1U),
	};

	queue(s, &b, now);
}

void light_set(struct light_state *s, enum light_layer layer, bool on, uint32_t now)
{
	const uint8_t bit = (uint8_t)(1U << layer);

	if (on && (s->layers & bit) == 0) {
		s->since[layer] = now;
		s->layers |= bit;
	} else if (!on) {
		s->layers &= (uint8_t)~bit;
	}
}

void light_show(struct light_state *s, const struct light_style *style, uint32_t now)
{
	s->style = *style;
	s->show = true;
	s->show_since = now;
}

struct light_rgb light_frame(struct light_state *s, uint32_t now, uint32_t *next)
{
	while (s->queued > 0) {
		const struct light_blink *b = &s->queue[0];
		const uint32_t period = (uint32_t)b->on_ms + b->off_ms;
		const uint32_t lasts = period * b->count;
		const uint32_t t = now - s->queue_since;

		if (t < lasts) {
			return blink(b->color, t, b->on_ms, b->off_ms, next);
		}
		/* A gap before the next message, and before a state comes back */
		if (t < lasts + GAP_MS) {
			*next = lasts + GAP_MS - t;
			return dark;
		}
		s->queue_since += lasts + GAP_MS;
		s->queued--;
		memmove(&s->queue[0], &s->queue[1], s->queued * sizeof(s->queue[0]));
	}
	if (s->show) {
		const uint32_t t = now - s->show_since;

		if (t < LIGHT_SHOW_MS) {
			const struct light_rgb c = effect(&s->style, t, next);

			*next = *next < LIGHT_SHOW_MS - t ? *next : LIGHT_SHOW_MS - t;
			return c;
		}
		s->show = false;
	}
	for (enum light_layer l = 0; l < LIGHT_LAYERS; l++) {
		if (s->layers & (1U << l)) {
			return state_color(l, now - s->since[l], next);
		}
	}
	*next = LIGHT_NO_CHANGE;
	return dark;
}
