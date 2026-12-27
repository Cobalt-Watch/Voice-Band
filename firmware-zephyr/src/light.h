/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The language of the only LED of the band, its whole display. Pure logic,
 * tested on the PC (tests/host/test_light.c); led.c drives the PWM from it.
 *
 * Blinks say what just happened, one after the other; states last. Every
 * message differs by its count or its rhythm too, not by its colour alone.
 *
 *   blinks  blue x1       note kept, or phone called
 *           green x1 long the app understood
 *           red x2        the app did not understand
 *           red x4 fast   nothing recorded (no room, a fault)
 *           green x3      a phone is paired; red x3: the pairing failed
 *           amber x1      battery low, after another message
 *           1 to 4        the battery in quarters: green, amber, red
 *   states  red blinking  recording
 *           white fast    two clicks then held: update or reset to come
 *           blue breath   the app is thinking
 *           white breath  a phone may pair
 *           amber breath  charging; green steady, dim: charged
 */

#ifndef VOICE_BAND_LIGHT_H
#define VOICE_BAND_LIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LIGHT_SHOW_MS    1500U /* the light the app asks for (key 0x05) */
#define LIGHT_STEP_MS    40U
#define LIGHT_BREATHE_MS 2000U
#define LIGHT_BLINK_MS   250U
#define LIGHT_RAINBOW_MS 1500U
#define LIGHT_NO_CHANGE  UINT32_MAX
#define LIGHT_QUEUE      4U

struct light_rgb {
	uint8_t r;
	uint8_t g;
	uint8_t b;
};

/* The light the app asks for: an effect (LINK_LIGHT_*) and a colour */
struct light_style {
	uint8_t effect;
	struct light_rgb color;
};

#define LIGHT_STYLE_DEFAULT { .effect = 0, .color = { 255, 255, 255 } }

/* States, the first one on wins */
enum light_layer {
	LIGHT_SERVICE,
	LIGHT_RECORDING,
	LIGHT_WAITING,
	LIGHT_PAIRING,
	LIGHT_CHARGING,
	LIGHT_CHARGED,
	LIGHT_LAYERS,
};

enum light_says {
	LIGHT_SAYS_KEPT,
	LIGHT_SAYS_CALLING,
	LIGHT_SAYS_UNDERSTOOD,
	LIGHT_SAYS_NOT_UNDERSTOOD,
	LIGHT_SAYS_NOT_RECORDED,
	LIGHT_SAYS_PAIRED,
	LIGHT_SAYS_PAIRING_FAILED,
	LIGHT_SAYS_LOW,
	LIGHT_SAYS_HELLO, /* the band starts */
};

struct light_blink {
	struct light_rgb color;
	uint16_t on_ms;
	uint16_t off_ms;
	uint8_t count;
};

struct light_state {
	struct light_blink queue[LIGHT_QUEUE];
	uint8_t queued;
	uint32_t queue_since; /* when queue[0] began */
	uint8_t layers;       /* a bit per enum light_layer */
	uint32_t since[LIGHT_LAYERS];
	struct light_style style;
	bool show;            /* the light of the app */
	uint32_t show_since;
};

void light_init(struct light_state *s);

/* The value of Cobalt Link key 0x05: effect, red, green, blue. False when it
 * is short, its effect unknown, or its colour black where one is used. */
bool light_style_parse(const uint8_t *value, size_t len, struct light_style *out);
size_t light_style_put(const struct light_style *style, uint8_t *out, size_t room);

void light_say(struct light_state *s, enum light_says what, uint32_t now);
void light_battery(struct light_state *s, uint8_t percent, uint32_t now);
void light_set(struct light_state *s, enum light_layer layer, bool on, uint32_t now);
void light_show(struct light_state *s, const struct light_style *style, uint32_t now);

/* The colour now, and in how many ms it may change (LIGHT_NO_CHANGE: not
 * before the next call of the functions above) */
struct light_rgb light_frame(struct light_state *s, uint32_t now, uint32_t *next);

#endif /* VOICE_BAND_LIGHT_H */
