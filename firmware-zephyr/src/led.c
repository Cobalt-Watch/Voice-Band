/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The RGB LED of the band, see led.h. After led.c of the CB-91AI watch: the
 * pins are outputs before the PWM uses them, as its driver leaves them inputs
 * while suspended and only writes the output register for 0 and 100 %. A dark
 * LED sets every channel to 0, and the driver then stops the PWM.
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/logging/log.h>

#include "led.h"

LOG_MODULE_REGISTER(band_led, LOG_LEVEL_INF);

static const struct pwm_dt_spec channels[3] = {
	PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_red)),
	PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_green)),
	PWM_DT_SPEC_GET(DT_NODELABEL(pwm_led_blue)),
};

static const struct gpio_dt_spec pins[3] = {
	GPIO_DT_SPEC_GET(DT_NODELABEL(led_red), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(led_green), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(led_blue), gpios),
};

static struct k_spinlock lock;
static struct light_state state; /* under the lock */
static uint8_t shown[3];         /* the work queue's own */
static atomic_t lit;
static bool ready;

static void render(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(led_work, render);

static void show(struct light_rgb c)
{
	const uint8_t want[3] = { c.r, c.g, c.b };

	for (size_t i = 0; i < ARRAY_SIZE(channels); i++) {
		if (want[i] != shown[i]) {
			const uint32_t pulse =
				(uint32_t)((uint64_t)channels[i].period * want[i] / 255U);

			if (pwm_set_pulse_dt(&channels[i], pulse) == 0) {
				shown[i] = want[i];
			}
		}
	}
	atomic_set(&lit, (shown[0] | shown[1] | shown[2]) != 0U);
}

bool led_lit(void)
{
	return atomic_get(&lit) != 0;
}

static void render(struct k_work *work)
{
	uint32_t next;
	struct light_rgb c;
	k_spinlock_key_t key = k_spin_lock(&lock);

	ARG_UNUSED(work);
	c = light_frame(&state, k_uptime_get_32(), &next);
	k_spin_unlock(&lock, key);
	show(c);
	if (next != LIGHT_NO_CHANGE) {
		/* Scheduled, not rescheduled: a change of the loop meanwhile keeps
		 * its place, at once */
		(void)k_work_schedule(&led_work, K_MSEC(MAX(next, 1U)));
	}
}

static void refresh(void)
{
	if (ready) {
		(void)k_work_reschedule(&led_work, K_NO_WAIT);
	}
}

int led_init(void)
{
	light_init(&state);
	for (size_t i = 0; i < ARRAY_SIZE(channels); i++) {
		int err;

		if (!pwm_is_ready_dt(&channels[i]) || !gpio_is_ready_dt(&pins[i])) {
			return -ENODEV;
		}
		err = gpio_pin_configure_dt(&pins[i], GPIO_OUTPUT_INACTIVE);
		if (err) {
			return err;
		}
		(void)pwm_set_pulse_dt(&channels[i], 0);
	}
	ready = true;
	return 0;
}

void led_say(enum light_says what)
{
	k_spinlock_key_t key = k_spin_lock(&lock);

	light_say(&state, what, k_uptime_get_32());
	k_spin_unlock(&lock, key);
	refresh();
}

void led_battery(uint8_t percent)
{
	k_spinlock_key_t key = k_spin_lock(&lock);

	light_battery(&state, percent, k_uptime_get_32());
	k_spin_unlock(&lock, key);
	refresh();
}

void led_set(enum light_layer layer, bool on)
{
	bool changed;
	k_spinlock_key_t key = k_spin_lock(&lock);

	changed = ((state.layers & BIT(layer)) != 0U) != on;
	light_set(&state, layer, on, k_uptime_get_32());
	k_spin_unlock(&lock, key);
	if (changed) {
		refresh();
	}
}

void led_show(const struct light_style *style)
{
	k_spinlock_key_t key = k_spin_lock(&lock);

	light_show(&state, style, k_uptime_get_32());
	k_spin_unlock(&lock, key);
	refresh();
}
