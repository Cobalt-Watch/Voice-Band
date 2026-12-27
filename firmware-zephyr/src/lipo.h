/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * What is left of the LiPo cell, from its voltage at rest. The usual discharge
 * curve of a one-cell LiPo, not measured on the cell of the band. Pure C.
 */

#ifndef VOICE_BAND_LIPO_H
#define VOICE_BAND_LIPO_H

#include <stdint.h>

#define LIPO_LOW_PERCENT 15U /* the LED says so */

uint8_t lipo_percent(int32_t mv);

#endif /* VOICE_BAND_LIPO_H */
