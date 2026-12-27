/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>

#include "lipo.h"

static const struct {
	int16_t mv;
	uint8_t percent;
} points[] = {
	{ 4180, 100 }, { 4060, 90 }, { 3980, 80 }, { 3920, 70 }, { 3870, 60 }, { 3820, 50 },
	{ 3790, 40 },  { 3770, 30 }, { 3740, 20 }, { 3680, 10 }, { 3450, 5 },  { 3300, 0 },
};

uint8_t lipo_percent(int32_t mv)
{
	if (mv >= points[0].mv) {
		return points[0].percent;
	}
	for (size_t i = 1; i < sizeof(points) / sizeof(points[0]); i++) {
		if (mv >= points[i].mv) {
			const int32_t span_mv = points[i - 1].mv - points[i].mv;
			const int32_t span_pc = points[i - 1].percent - points[i].percent;

			return (uint8_t)(points[i].percent +
					 ((mv - points[i].mv) * span_pc + span_mv / 2) / span_mv);
		}
	}
	return 0;
}
