/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The LiPo cell, read behind the divider of the XIAO, see battery.h. The
 * charger works alone, at 50 mA: P0.13, left as it is, would double it, a lot
 * for a cell of 110 mAh.
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <nrfx.h>

#include "battery.h"

#define USER DT_PATH(zephyr_user)
/* 338 k against the capacitor of the input, if the board has one */
#define SETTLE_MS 200

static const struct adc_dt_spec vbat = ADC_DT_SPEC_GET(USER);
static const struct gpio_dt_spec enable = GPIO_DT_SPEC_GET(USER, vbat_enable_gpios);
static const struct gpio_dt_spec charge = GPIO_DT_SPEC_GET(USER, charge_gpios);

int battery_init(void)
{
	int err;

	if (!adc_is_ready_dt(&vbat) || !gpio_is_ready_dt(&enable) || !gpio_is_ready_dt(&charge)) {
		return -ENODEV;
	}
	/* For good, never only for a reading: see the overlay of the board */
	err = gpio_pin_configure_dt(&enable, GPIO_OUTPUT_ACTIVE);
	if (err == 0) {
		err = gpio_pin_configure_dt(&charge, GPIO_INPUT);
	}
	if (err == 0) {
		err = adc_channel_setup_dt(&vbat);
	}
	/* The divider settles: it was open until now */
	k_msleep(SETTLE_MS);
	return err;
}

int battery_mv(int32_t *mv)
{
	int16_t sample = 0;
	struct adc_sequence seq = {
		.buffer = &sample,
		.buffer_size = sizeof(sample),
	};
	int32_t value;
	int err = adc_sequence_init_dt(&vbat, &seq);

	if (err == 0) {
		err = adc_read_dt(&vbat, &seq);
	}
	value = MAX(sample, 0);
	if (err == 0) {
		err = adc_raw_to_millivolts_dt(&vbat, &value);
	}
	if (err == 0) {
		*mv = value * DT_PROP_BY_IDX(USER, vbat_divider, 1) /
		      DT_PROP_BY_IDX(USER, vbat_divider, 0);
	}
	return err;
}

bool battery_usb(void)
{
	return (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0U;
}

bool battery_charging(void)
{
	return battery_usb() && gpio_pin_get_dt(&charge) > 0;
}
