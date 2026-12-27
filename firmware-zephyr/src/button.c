/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The button of the band, see button.h. It may be wired to either of two pins
 * (the overlay of the board): pressed on one is pressed.
 *
 * A button held longer than any note is taken for stuck (stuck.h): its pull-up,
 * some 0.25 mA, is let go, and tried again once a minute.
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "button.h"
#include "events.h"
#include "stuck.h"

LOG_MODULE_REGISTER(band_button, LOG_LEVEL_INF);

/* The pull-up against the capacitance of the wires */
#define PROBE_SETTLE_US 10

#define KEY(node, prop, i) GPIO_DT_SPEC_GET_BY_IDX(node, prop, i),
static const struct gpio_dt_spec keys[] = {
	DT_FOREACH_PROP_ELEM(DT_PATH(zephyr_user), button_gpios, KEY)
};

BUILD_ASSERT(STUCK_HELD_MS >= CONFIG_CB91AI_WATCH_NOTE_MAX_S * 1000U + 60000U,
	     "a note this long would be taken for a stuck button: raise STUCK_HELD_MS");

static struct gpio_callback callbacks[ARRAY_SIZE(keys)];
static struct gesture_state machine;
static struct stuck stuck_state;
static atomic_t pending;
static atomic_t moved_at;

/* False when the queue was full and the event dropped */
static bool wake_loop(void)
{
	if (atomic_cas(&pending, 0, 1) && !evt_post(EVT_BUTTON_EDGE, 0, 0, 0)) {
		atomic_set(&pending, 0);
		return false;
	}
	return true;
}

static void edge_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	atomic_set(&moved_at, (atomic_val_t)k_uptime_get_32());
	(void)wake_loop();
}

static void deadline_expired(struct k_timer *timer)
{
	/* No edge comes after a deadline: dropped, it comes again a little later */
	if (!wake_loop()) {
		k_timer_start(timer, K_MSEC(100), K_NO_WAIT);
	}
}

static K_TIMER_DEFINE(deadline_timer, deadline_expired, NULL);

static bool pressed(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		if (gpio_pin_get_dt(&keys[i]) > 0) {
			return true;
		}
	}
	return false;
}

static int listen(bool on)
{
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		int err;

		if (on) {
			err = gpio_pin_interrupt_configure_dt(&keys[i], GPIO_INT_EDGE_BOTH);
		} else {
			(void)gpio_pin_interrupt_configure_dt(&keys[i], GPIO_INT_DISABLE);
			err = gpio_pin_configure(keys[i].port, keys[i].pin, GPIO_DISCONNECTED);
		}
		if (err) {
			return err;
		}
	}
	return 0;
}

static int connect_inputs(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		const int err = gpio_pin_configure_dt(&keys[i], GPIO_INPUT);

		if (err) {
			return err;
		}
	}
	return 0;
}

int button_init(void)
{
	static const struct gesture_cfg cfg = GESTURE_CFG_V1;
	int err;

	gesture_init(&machine, &cfg, 1);
	stuck_init(&stuck_state, 1);
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		if (!gpio_is_ready_dt(&keys[i])) {
			return -ENODEV;
		}
		gpio_init_callback(&callbacks[i], edge_isr, BIT(keys[i].pin));
		err = gpio_add_callback(keys[i].port, &callbacks[i]);
		if (err) {
			return err;
		}
	}
	err = connect_inputs();
	if (err == 0) {
		err = listen(true);
	}
	/* Already held: it counts from now */
	(void)wake_loop();
	return err;
}

size_t button_process(struct gesture *out)
{
	const uint32_t now = k_uptime_get_32();
	uint32_t level = 0;
	uint32_t wait = 0;
	uint32_t stuck_wait;
	bool timed;
	size_t n;

	/* First: an edge from here on posts again */
	atomic_set(&pending, 0);
	if (stuck_due(&stuck_state, now) != 0U) {
		bool down;

		(void)connect_inputs();
		k_busy_wait(PROBE_SETTLE_US);
		down = pressed();
		stuck_probed(&stuck_state, 0, down, now);
		(void)listen(!down);
	}
	if (stuck_state.stuck == 0U && pressed()) {
		level = 1;
	}
	if (stuck_update(&stuck_state, (uint8_t)level, now) != 0U) {
		(void)listen(false);
		LOG_WRN("button held %u s: taken for stuck", STUCK_HELD_MS / 1000U);
	}
	if (stuck_state.stuck != 0U) {
		level = 0;
	}
	n = gesture_update(&machine, level, now, out);
	timed = gesture_next(&machine, now, &wait);
	if (stuck_next(&stuck_state, now, &stuck_wait) && (!timed || stuck_wait < wait)) {
		wait = stuck_wait;
		timed = true;
	}
	if (timed) {
		k_timer_start(&deadline_timer, K_MSEC(wait), K_NO_WAIT);
	} else {
		k_timer_stop(&deadline_timer);
	}
	return n;
}

uint32_t button_changed_at(void)
{
	return (uint32_t)atomic_get(&moved_at);
}

bool button_down(void)
{
	return machine.b[0].raw;
}

bool button_stuck(void)
{
	return stuck_state.stuck != 0U;
}

void button_wake_from_off(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		(void)gpio_pin_configure_dt(&keys[i], GPIO_INPUT);
		(void)gpio_pin_interrupt_configure_dt(&keys[i], GPIO_INT_LEVEL_ACTIVE);
	}
}
