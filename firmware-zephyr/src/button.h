/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The button of the band. Its edges wake the event loop; the loop reads the
 * level and runs the gesture machine of lib/gesture.c, which says when to look
 * again: nothing polls. After buttons.c of the CB-91AI watch.
 */

#ifndef VOICE_BAND_BUTTON_H
#define VOICE_BAND_BUTTON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gesture.h"

int button_init(void);

/* On EVT_BUTTON_EDGE, from the event loop only: what the button did since the
 * last call, oldest first; `out` has room for GESTURE_OUT_MAX(1). */
size_t button_process(struct gesture *out);

/* When it last moved, in ms of uptime, stamped by its interrupt */
uint32_t button_changed_at(void);
bool button_down(void);

/* Taken for stuck (stuck.h), for the status line */
bool button_stuck(void);

/* Before System OFF: a press starts the band again */
void button_wake_from_off(void);

#endif /* VOICE_BAND_BUTTON_H */
