/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * What the event loop (main.c) lends the rest of the firmware. Same names as on
 * the CB-91AI watch, whose link.c uses them.
 */

#ifndef CB91AI_WATCH_WATCH_H
#define CB91AI_WATCH_WATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The cell at the last reading, in mV (0 before the first) */
uint16_t watch_battery_mv(void);

/* The light the app asks for (Cobalt Link key 0x05, light.h), shown at once:
 * false when refused */
bool watch_set_light(const uint8_t *value, size_t len);
size_t watch_light(uint8_t *out, size_t room);

/* The name (key 0x06): false when refused (1 to 11 bytes of printable ASCII);
 * taken once the link is down, and kept through the reset */
bool watch_set_name(const uint8_t *value, size_t len);
size_t watch_name(uint8_t *out, size_t room);

/* The status line: version, cell, uptime, radio, clock... */
size_t watch_status(char *buf, size_t room);

/* A take of `seconds` for the harness (CONFIG_CB91AI_WATCH_DEBUG_TAKE): false
 * when one runs already */
bool watch_debug_take(uint8_t seconds);

#endif /* CB91AI_WATCH_WATCH_H */
