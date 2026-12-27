/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The LiPo cell and the USB supply.
 */

#ifndef VOICE_BAND_BATTERY_H
#define VOICE_BAND_BATTERY_H

#include <stdbool.h>
#include <stdint.h>

int battery_init(void);

/* The voltage of the cell, in mV. 0 on success. */
int battery_mv(int32_t *mv);

/* 5 V on the USB connector */
bool battery_usb(void);

/* The charger says the cell takes current */
bool battery_charging(void);

#endif /* VOICE_BAND_BATTERY_H */
