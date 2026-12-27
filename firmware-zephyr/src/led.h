/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The RGB LED of the band: what light.c decides, on three PWM channels. From
 * the event loop only; the colours move on in a work item of the system work
 * queue, so the loop never waits for an animation.
 */

#ifndef VOICE_BAND_LED_H
#define VOICE_BAND_LED_H

#include <stdbool.h>
#include <stdint.h>

#include "light.h"

int led_init(void);
void led_say(enum light_says what);
void led_battery(uint8_t percent);
void led_set(enum light_layer layer, bool on);
void led_show(const struct light_style *style);

/* Some colour on the LED now: its current would weigh on a reading of the
 * cell */
bool led_lit(void);

#endif /* VOICE_BAND_LED_H */
