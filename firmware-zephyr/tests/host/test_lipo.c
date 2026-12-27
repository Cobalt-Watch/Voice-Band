/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 */

#include "harness.h"
#include "lipo.h"

static void the_curve(void)
{
	CHECK_EQ(lipo_percent(4300), 100);
	CHECK_EQ(lipo_percent(4180), 100);
	CHECK_EQ(lipo_percent(4120), 95);
	CHECK_EQ(lipo_percent(3820), 50);
	CHECK_EQ(lipo_percent(3300), 0);
	CHECK_EQ(lipo_percent(0), 0);
	CHECK_EQ(lipo_percent(-5), 0);
}

static void never_up_as_the_cell_goes_down(void)
{
	for (int32_t mv = 4400; mv > 2500; mv--) {
		CHECK(lipo_percent(mv - 1) <= lipo_percent(mv));
	}
}

int main(void)
{
	RUN(the_curve);
	RUN(never_up_as_the_cell_goes_down);
	return harness_report("lipo");
}
