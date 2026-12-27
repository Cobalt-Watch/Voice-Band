/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The Voice Band: event loop. After main.c of the CB-91AI watch, without its
 * glass, its accelerometer and its updates over the air.
 *
 * A note is spoken with the button held, kept in the flash, and the phone is
 * called; it comes, takes the notes over Cobalt Link and says whether it
 * understood, on the LED. The radio is silent the rest of the time. Anything
 * that wants something done posts an event; this thread is the only one that
 * decides.
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/app_version.h>
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/task_wdt/task_wdt.h>
#include <nrfx.h>

#include "band.h"
#include "battery.h"
#include "button.h"
#include "clock.h"
#include "counters.h"
#include "daily.h"
#include "events.h"
#include "led.h"
#include "link.h"
#include "link_proto.h"
#include "lipo.h"
#include "notes.h"
#include "pairing.h"
#include "radio.h"
#include "recall.h"
#include "recorder.h"
#include "watch.h"

LOG_MODULE_REGISTER(band, LOG_LEVEL_INF);

/* The software channel: a hung loop is caught well before the hardware one */
#define WDT_SOFT_TIMEOUT_MS 10000
/* The loop wakes at least this often, to feed that channel and see the USB */
#define LOOP_WAKE_MS        5000
#define STATUS_PERIOD_S     60
/* Bluetooth failed to start: a reset this much later */
#define RADIO_RETRY_MS      30000
#define NOTE_MAX_MS         (CONFIG_CB91AI_WATCH_NOTE_MAX_S * 1000U)
/* The cell is read this long after a link or a note, once it has recovered */
#define CELL_SETTLE_S       30U
/* Under this, the reading is no cell at all (a board powered by a probe) */
#define CELL_NONE_MV        2500
/* What the bootloader of the XIAO (Adafruit nRF52, and its OTAFIX build) reads
 * in GPREGRET to open its USB drive; it goes back to the application by itself
 * after 3 s when no computer is there */
#define BOOTLOADER_UF2      0x57
/* The button named in EVENT: the one of the voice on the watch (A), so that the
 * app needs to know one only */
#define VOICE_BUTTON        2U

static const struct device *const hw_wdt = DEVICE_DT_GET(DT_ALIAS(watchdog0));
static int wdt_channel = -1;

static struct band band;
static uint32_t boot_reset_cause;
static int64_t radio_retry_at; /* 0: Bluetooth runs */
static uint16_t cell_mv;
static uint8_t cell_percent;
static uint8_t cell_empty; /* readings in a row under the last of the cell */
static uint32_t take_end_s;
static struct light_style light_style = LIGHT_STYLE_DEFAULT;
/* The name the phone gave, taken once the link is down */
static char name_to_be[LINK_NAME_MAX + 1];
static bool save_name;
/* The take under way, still to stop or drop while `take_live` */
static uint32_t take_seq;
static bool take_live;
/* The last take whose end was handled, the last note announced to the phone */
static uint32_t handled_seq;
static uint32_t announced_id;
static uint32_t recall_again;
static uint32_t recall_calls;
/* The reset: marked in the settings until the notes are erased and the bond
 * forgotten, so that a cut finishes it at the next boot */
#define SETTING_RESETTING "band/resetting"
#define RESET_ERASE_MAX_MS 20000
static bool resetting;
static bool reset_marked;
static bool reset_unpaired;
static bool reset_erased;
static int64_t reset_reboot_at;

static void wdt_kick(void)
{
	if (wdt_channel >= 0) {
		task_wdt_feed(wdt_channel);
	}
}

/* The loop fed its channel no more: held here with the interrupts locked, the
 * hardware watchdog bites, and the next boot counts it (counters.c) */
static void loop_stalled(int channel, void *user_data)
{
	ARG_UNUSED(channel);
	ARG_UNUSED(user_data);
	(void)irq_lock();
	for (;;) {
		arch_nop();
	}
}

static void restart(void)
{
	clock_retain();
	wdt_kick();
	sys_reboot(SYS_REBOOT_WARM);
}

static void status_expired(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	(void)evt_post(EVT_STATUS, 0, 0, 0);
}

static K_TIMER_DEFINE(status_timer, status_expired, NULL);

/* ---- The journal of the temperature and the cell --------------------------- */

/* A record every 10 minutes of UTC in the tail of the flash (tlog.h), read by
 * the phone: how long the cell really lasts, without any instrument. None is
 * written during a take or in the first minute after boot. */
#define JOURNAL_PERIOD_S 600U
#define JOURNAL_QUIET_MS 60000
static int64_t journal_mark_ms;
static struct tlog_record journal_waiting;
static bool journal_waits;

static void journal_expired(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	(void)evt_post(EVT_JOURNAL, 0, 0, 0);
}

static K_TIMER_DEFINE(journal_timer, journal_expired, NULL);

static void journal_arm(void)
{
	int64_t now_ms;

	if (!clock_is_set()) {
		k_timer_stop(&journal_timer);
		return;
	}
	now_ms = clock_now_ms();
	journal_mark_ms = tlog_next_mark(now_ms, JOURNAL_PERIOD_S);
	k_timer_start(&journal_timer,
		      K_MSEC((uint32_t)(journal_mark_ms - now_ms) + TLOG_MARK_PAST_MS), K_NO_WAIT);
}

static void journal_flush(void)
{
	int err;

	if (!journal_waits || take_live || resetting || k_uptime_get() < JOURNAL_QUIET_MS) {
		return;
	}
	journal_waits = false;
	err = notes_journal_append(&journal_waiting, true);
	if (err) {
		LOG_WRN("journal record dropped (%d)", err);
	}
}

/* The thermometer of the nRF52840, in hundredths of a degree */
static int die_read(int32_t *centi)
{
	const struct device *const thermo = DEVICE_DT_GET(DT_NODELABEL(temp));
	struct sensor_value v;
	int err = device_is_ready(thermo) ? sensor_sample_fetch(thermo) : -ENODEV;

	if (err == 0) {
		err = sensor_channel_get(thermo, SENSOR_CHAN_DIE_TEMP, &v);
	}
	if (err == 0) {
		*centi = v.val1 * 100 + v.val2 / 10000;
	}
	return err;
}

static void journal_tick(void)
{
	/* Early, as a fast crystal's timer is: the same mark again */
	const bool early = clock_is_set() && tlog_early(clock_now_ms(), journal_mark_ms);
	int32_t mv = cell_mv;
	int32_t cc;

	journal_arm();
	if (!clock_is_set() || early || die_read(&cc) != 0) {
		return;
	}
	(void)battery_mv(&mv);
	journal_waiting = (struct tlog_record){
		.time_s = (uint32_t)(clock_now_ms() / 1000),
		.temp_cc = (int16_t)CLAMP(cc, INT16_MIN, INT16_MAX),
		.cell = (uint16_t)((uint32_t)CLAMP(mv, 0, (int32_t)TLOG_CELL_MV) |
				   (take_live ? TLOG_CELL_TAKE : 0U) |
				   (radio_connected() ? TLOG_CELL_LINK : 0U)),
	};
	journal_waits = true;
	journal_flush();
}

/* ---- The settings ------------------------------------------------------------ */

static int band_settings_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	ARG_UNUSED(len);
	ARG_UNUSED(read_cb);
	ARG_UNUSED(cb_arg);
	if (settings_name_steq(name, "resetting", NULL)) {
		reset_marked = true;
		return 0;
	}
	return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(voice_band, "band", NULL, band_settings_set, NULL, NULL);

/* The first firmware of the band kept a file system where the settings are now:
 * when they cannot be mounted over what it left, that area is erased, once */
static void settings_begin(void)
{
	const struct flash_area *area;

	if (settings_subsys_init() == 0) {
		return;
	}
	LOG_WRN("settings not readable: their area is erased");
	if (flash_area_open(PARTITION_ID(storage_partition), &area) == 0) {
		(void)flash_area_erase(area, 0, area->fa_size);
		flash_area_close(area);
	}
	wdt_kick();
	if (settings_subsys_init() != 0) {
		LOG_ERR("no settings");
	}
}

/* ---- What the loop lends the rest (watch.h) ------------------------------------ */

uint16_t watch_battery_mv(void)
{
	return cell_mv;
}

bool watch_set_light(const uint8_t *value, size_t len)
{
	struct light_style s;

	if (!light_style_parse(value, len, &s)) {
		return false;
	}
	light_style = s;
	led_show(&s);
	return true;
}

size_t watch_light(uint8_t *out, size_t room)
{
	return light_style_put(&light_style, out, room);
}

bool watch_set_name(const uint8_t *value, size_t len)
{
	if (!link_name_valid(value, len)) {
		return false;
	}
	memcpy(name_to_be, value, len);
	name_to_be[len] = '\0';
	save_name = true;
	return true;
}

size_t watch_name(uint8_t *out, size_t room)
{
	const char *name = save_name ? name_to_be : bt_get_name();
	const size_t len = MIN(strlen(name), room);

	memcpy(out, name, len);
	return len;
}

/* The name of the phone, written to the flash once no link is up */
static void name_flush(void)
{
	if (save_name && !radio_connected()) {
		save_name = false;
		if (bt_set_name(name_to_be) == 0) {
			radio_renamed();
		}
	}
}

/* Out of the box, the name of the first firmware: "Cobalt " and the end of the
 * address of the chip */
static void name_default(void)
{
	char name[LINK_NAME_MAX + 1];

	if (strcmp(bt_get_name(), CONFIG_BT_DEVICE_NAME) == 0) {
		(void)snprintf(name, sizeof(name), "Cobalt %04X",
			       (unsigned int)(NRF_FICR->DEVICEADDR[0] & 0xFFFFU));
		(void)bt_set_name(name);
		radio_renamed();
	}
}

size_t watch_status(char *buf, size_t room)
{
	uint32_t interval_us = 0;
	uint16_t latency = 0;
	uint16_t timeout_10ms = 0;
	int n;

	if (room == 0) {
		return 0;
	}
	(void)radio_link_params(&interval_us, &latency, &timeout_10ms);
	n = snprintf(buf, room,
		     "%s band bat=%u pc=%u usb=%u up=%us rst=%x conn=%u adv=%s call=%us end=%us "
		     "again=%u t=%c ppb=%d lost=%u refused=%u dis=%02x log=%u stk=%u boot=%u/%u "
		     "cp=%u/%u/%u",
		     APP_VERSION_EXTENDED_STRING, cell_mv, cell_percent,
		     battery_charging() ? 2U : (battery_usb() ? 1U : 0U),
		     (unsigned int)(k_uptime_get() / 1000), (unsigned int)boot_reset_cause,
		     radio_connections(), radio_adv_mode(), (unsigned int)radio_last_call_s(),
		     (unsigned int)radio_last_link_end_s(), (unsigned int)recall_again,
		     !clock_is_set()                            ? '-'
		     : (clock_flags() & CLOCK_FLAG_APPROXIMATE) ? '~'
								: 'y',
		     (int)clock_ppb(), (unsigned int)evt_dropped(), (unsigned int)link_refused(),
		     radio_last_disconnect_reason(), (unsigned int)notes_journal_next(),
		     button_stuck() ? 1U : 0U, counters_boots(), counters_bites(),
		     (unsigned int)(interval_us / 1000U), latency, timeout_10ms * 10U);
	if (n < 0) {
		return 0;
	}
	if ((size_t)n >= room) {
		/* Cut after the last whole field */
		size_t len = room - 1;

		while (len > 0 && buf[len] != ' ') {
			len--;
		}
		buf[len] = '\0';
		return len;
	}
	return (size_t)n;
}

/* ---- The cell --------------------------------------------------------------- */

/* From the system work queue, where ATT never waits for a buffer (link.c) */
static atomic_t bas_percent = ATOMIC_INIT(100);

static void bas_update(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)bt_bas_set_battery_level((uint8_t)atomic_get(&bas_percent));
}

static K_WORK_DEFINE(bas_work, bas_update);

/* System OFF, the notes safe in the flash: the button or the USB starts the
 * band again, from its boot */
static void switch_off(void)
{
	LOG_WRN("cell empty (%u mV): off", cell_mv);
	led_say(LIGHT_SAYS_NOT_RECORDED);
	k_msleep(1000);
	wdt_kick();
	button_wake_from_off();
	sys_poweroff();
}

/* Read when nothing draws on it: a link, a take or the LED make it sag */
static void cell_read(void)
{
	const uint32_t now = (uint32_t)(k_uptime_get() / 1000);
	const uint32_t busy_until = MAX(radio_last_link_end_s(), take_end_s);
	int32_t mv;

	if (cell_mv != 0U && (radio_connected() || take_live || recorder_busy() || led_lit() ||
			      (busy_until != 0U && now < busy_until + CELL_SETTLE_S))) {
		return;
	}
	if (battery_mv(&mv) != 0) {
		return;
	}
	cell_mv = (uint16_t)CLAMP(mv, 0, UINT16_MAX);
	cell_percent = lipo_percent(mv);
	atomic_set(&bas_percent, cell_percent);
	(void)k_work_submit(&bas_work);
	if (mv > CELL_NONE_MV && mv < CONFIG_VOICE_BAND_EMPTY_MV && !battery_usb()) {
		cell_empty++;
	} else {
		cell_empty = 0;
	}
}

static bool cell_low(void)
{
	return cell_mv > CELL_NONE_MV && cell_percent <= LIPO_LOW_PERCENT && !battery_usb();
}

/* ---- The reset ----------------------------------------------------------------- */

/* The mark first, then no note offered any more, the take under way dropped,
 * the bond forgotten, and the notes and the journal erased by the audio
 * thread, reset_end() when it says so. The name and the calibration of the
 * crystal stay: they belong to the band. */
static void reset_begin(void)
{
	const uint8_t one = 1;

	LOG_WRN("reset: bond and notes");
	resetting = true;
	(void)settings_save_one(SETTING_RESETTING, &one, sizeof(one));
	notes_hide(true);
	if (take_live) {
		recorder_drop(take_seq);
		take_live = false;
	}
	led_set(LIGHT_RECORDING, false);
	if (radio_retry_at == 0) {
		reset_unpaired = pairing_reset();
	}
	save_name = false;
	journal_waits = false;
	recorder_wipe();
}

static void reset_end(bool wiped)
{
	if (!resetting) {
		return;
	}
	if (wiped && reset_unpaired) {
		(void)settings_delete(SETTING_RESETTING);
		notes_hide(false);
		resetting = false;
		LOG_WRN("reset done");
	} else {
		/* Marked still: the next boot starts it again, the notes hidden */
		LOG_ERR("reset unfinished");
	}
	reset_erased = true;
}

/* ---- The takes ------------------------------------------------------------------- */

static void take_start(uint32_t max_ms, bool latched)
{
	struct recorder_take t = {
		.tz_minutes = clock_tz_minutes(),
		.time_approx = (clock_flags() & CLOCK_FLAG_APPROXIMATE) != 0,
		.max_ms = max_ms,
		/* The release ends the note, not the silence: a finger that holds
		 * the button is a better sign than a voice detector */
		.until_silence = false,
		.latched = latched,
	};

	if (take_live) {
		recorder_drop(take_seq); /* one of the harness: the wearer wins */
	}
	if (clock_is_set()) {
		t.utc_ms = clock_now_ms();
	}
	take_seq = recorder_start(&t);
	take_live = true;
	led_set(LIGHT_RECORDING, latched);
}

#if defined(CONFIG_CB91AI_WATCH_DEBUG_TAKE)
bool watch_debug_take(uint8_t seconds)
{
	if (take_live || recorder_busy() || resetting) {
		return false;
	}
	take_start(seconds * 1000U, true);
	return true;
}
#endif

/* A take is over (EVT_AUDIO_STOPPED, or found over at a wake-up should that
 * event have been lost): blue for a note kept, red for one that could not be,
 * and the phone is offered the note, or called */
static void take_over(void)
{
	uint8_t end;
	uint32_t id;
	const uint32_t seq = recorder_result(&end, &id);
	uint32_t last;

	if (seq == 0 || seq == handled_seq) {
		return;
	}
	handled_seq = seq;
	take_end_s = (uint32_t)(k_uptime_get() / 1000);
	if (seq == take_seq) {
		take_seq = 0;
		take_live = false;
		led_set(LIGHT_RECORDING, false);
		band_take_ended(&band);
	}
	LOG_INF("take %u over: end %u, note %u", seq, end, id);
	if (id != 0) {
		led_say(LIGHT_SAYS_KEPT);
		if (cell_low()) {
			led_say(LIGHT_SAYS_LOW);
		}
	} else if (end != RECORDER_DROPPED) {
		led_say(LIGHT_SAYS_NOT_RECORDED);
	}
	last = notes_last_id();
	if (last > announced_id) {
		announced_id = last;
		if (link_in_session()) {
			(void)link_note_added(last);
		} else {
			radio_call(RADIO_REASON_NOTE);
		}
	}
}

/* ---- The calls of the phone ------------------------------------------------------- */

static bool reachable(void)
{
	return pairing_bonded() || IS_ENABLED(CONFIG_CB91AI_WATCH_LINK_OPEN);
}

/* While a note waits, the phone is called again: after 15 min of silence, then
 * 30, then every hour (recall.h) */
static void recall_check(void)
{
	if (radio_calls() != recall_calls) {
		/* Called since for another reason: the rhythm starts again */
		recall_again = 0;
		recall_calls = radio_calls();
	}
	if (recall_due((uint32_t)(k_uptime_get() / 1000), radio_last_call_s(),
		       radio_last_link_end_s(), recall_again, radio_connected(), reachable()) &&
	    notes_count() > 0) {
		radio_call(RADIO_REASON_NOTE);
		recall_again++;
		recall_calls = radio_calls();
	}
}

/* A day without the phone: called once, for the time and the journal */
static void daily_check(void)
{
	if (daily_due((uint32_t)(k_uptime_get() / 1000), radio_last_call_s(), RECALL_WINDOW_S,
		      radio_last_link_end_s(), DAILY_PERIOD_S, radio_connected(), reachable()) &&
	    notes_count() == 0) {
		radio_call(RADIO_REASON_DAILY);
	}
}

/* ---- The button ------------------------------------------------------------------- */

static void apply(uint32_t fx)
{
	if (fx & BAND_FX_TAKE_START) {
		take_start(NOTE_MAX_MS, false);
	}
	if (fx & BAND_FX_TAKE_KEEP) {
		recorder_keep(take_seq);
		led_set(LIGHT_RECORDING, true);
	}
	if (fx & BAND_FX_TAKE_STOP) {
		recorder_stop(take_seq, button_changed_at());
		take_live = false;
		led_set(LIGHT_RECORDING, false);
	}
	if (fx & BAND_FX_TAKE_DROP) {
		recorder_drop(take_seq);
		take_live = false;
		led_set(LIGHT_RECORDING, false);
	}
	if (fx & BAND_FX_CALL) {
		led_say(LIGHT_SAYS_CALLING);
		if (cell_low()) {
			led_say(LIGHT_SAYS_LOW);
		}
		radio_call(RADIO_REASON_SYNC);
	}
	if (fx & BAND_FX_BATTERY) {
		led_battery(cell_percent);
	}
	if (fx & BAND_FX_SERVICE) {
		led_set(LIGHT_SERVICE, true);
	}
	if (fx & (BAND_FX_CANCEL | BAND_FX_UPDATE)) {
		led_set(LIGHT_SERVICE, false);
	}
	if (fx & BAND_FX_UPDATE) {
		LOG_WRN("to the bootloader");
		/* sys_reboot() does not pass its argument on (Zephyr 4.4, nRF52) */
		NRF_POWER->GPREGRET = BOOTLOADER_UF2;
		restart();
	}
	if ((fx & BAND_FX_RESET) && !resetting) {
		/* White until the restart */
		reset_begin();
		reset_reboot_at = k_uptime_get() + RESET_ERASE_MAX_MS;
	}
}

static void on_button(void)
{
	struct gesture gestures[GESTURE_OUT_MAX(1)];
	const size_t n = button_process(gestures);

	for (size_t i = 0; i < n; i++) {
		if (resetting || reset_reboot_at != 0) {
			continue; /* nothing more until the restart */
		}
		if (gestures[i].type == GESTURE_CLICK) {
			/* To the app, in a held session */
			(void)link_gesture(gestures[i].count, VOICE_BUTTON);
		}
		apply(band_gesture(&band, &gestures[i], link_in_session(), k_uptime_get_32()));
	}
}

/* ---- The link ---------------------------------------------------------------------- */

static void link_do(uint32_t todo)
{
	if (todo & LINK_DO_TIME) {
		int64_t utc_ms;
		int16_t tz;

		link_time(&utc_ms, &tz);
		clock_set(utc_ms, tz, true);
		journal_arm();
	}
	if (todo & LINK_DO_RESULT) {
		led_say(link_result() == LINK_RESULT_SUCCESS ? LIGHT_SAYS_UNDERSTOOD
							     : LIGHT_SAYS_NOT_UNDERSTOOD);
	}
}

/* The states of the LED that follow the rest */
static void led_follow(void)
{
	const bool usb = battery_usb();
	const bool charging = battery_charging();

	led_set(LIGHT_WAITING, link_waiting_result());
	led_set(LIGHT_PAIRING, radio_retry_at == 0 && !pairing_bonded() && !resetting &&
				       !IS_ENABLED(CONFIG_CB91AI_WATCH_LINK_OPEN) &&
				       (radio_advertising() || radio_connected()));
	led_set(LIGHT_CHARGING, charging);
	led_set(LIGHT_CHARGED, usb && !charging);
}

static void handle(const struct evt *e)
{
	switch (e->type) {
	case EVT_BUTTON_EDGE:
		on_button();
		break;
	case EVT_BLE_DISCONNECTED:
		link_closed();
		break;
	case EVT_LINK_OPEN:
		link_do(link_open());
		break;
	case EVT_LINK_RX:
		link_do(link_rx());
		break;
	case EVT_LINK_TX:
		link_do(link_tx());
		break;
	case EVT_LINK_TIMER:
		link_do(link_tick());
		break;
	case EVT_STATUS:
		cell_read();
		counters_keep();
		journal_flush();
		if (clock_is_set() && k_timer_remaining_get(&journal_timer) == 0U) {
			journal_arm();
		}
		break;
	case EVT_JOURNAL:
		journal_tick();
		break;
	case EVT_AUDIO_STOPPED:
		take_over();
		journal_flush();
		break;
	case EVT_NOTES_READY:
		/* Notes left from before the boot: the phone is called for them */
		announced_id = MAX(announced_id, notes_last_id());
		if (notes_count() > 0 && radio_reason() == RADIO_REASON_NONE && !radio_connected()) {
			radio_call(RADIO_REASON_NOTE);
		}
		break;
	case EVT_NOTES_WIPED:
		reset_end(e->arg != 0);
		break;
	case EVT_PAIRING:
		led_say(e->arg == PAIRING_BONDED ? LIGHT_SAYS_PAIRED : LIGHT_SAYS_PAIRING_FAILED);
		break;
	default:
		break;
	}
}

int main(void)
{
	uint32_t cause = 0;

	/* First of all: the watchdog of before a soft reset still runs */
	if (device_is_ready(hw_wdt) && task_wdt_init(hw_wdt) == 0) {
		wdt_channel = task_wdt_add(WDT_SOFT_TIMEOUT_MS, loop_stalled, NULL);
	}
	wdt_kick();
	LOG_INF("Voice Band %s", APP_VERSION_EXTENDED_STRING);
	if (hwinfo_get_reset_cause(&cause) == 0) {
		boot_reset_cause = cause;
	}

	settings_begin();
	(void)clock_init();
	(void)settings_load_subtree("band");
	counters_boot(boot_reset_cause);
	(void)hwinfo_clear_reset_cause();
	band_init(&band);
	if (led_init() != 0) {
		LOG_ERR("LED not ready");
	}
	if (battery_init() != 0) {
		LOG_ERR("cell reading not ready");
	}
	cell_read();
	if (cell_empty > 0) {
		switch_off(); /* woken on an empty cell */
	}
	if (button_init() != 0) {
		LOG_ERR("button not ready");
	}
	led_say(LIGHT_SAYS_HELLO);
	wdt_kick();
	if (radio_init() != 0) {
		/* bt_enable() cannot be called twice: a reset in a while */
		LOG_ERR("no Bluetooth: reset in %d s", RADIO_RETRY_MS / 1000);
		radio_retry_at = k_uptime_get() + RADIO_RETRY_MS;
	} else {
		name_default();
		if (reset_marked) {
			reset_begin(); /* cut short: finished first */
		}
		if (pairing_init() != 0) {
			LOG_ERR("pairing callbacks not registered");
		}
		if (!clock_is_set() || !pairing_bonded()) {
			/* Only the phone gives the time; a new band is to be found */
			radio_call(RADIO_REASON_SYNC);
		}
	}
	wdt_kick();
	k_timer_start(&status_timer, K_SECONDS(STATUS_PERIOD_S), K_SECONDS(STATUS_PERIOD_S));

	for (;;) {
		struct evt e;
		uint32_t wait = LOOP_WAKE_MS;
		uint32_t service_wait;

		if (band_next(&band, battery_usb(), k_uptime_get_32(), &service_wait)) {
			wait = MIN(wait, service_wait);
		}
		/* The only place this thread waits. The core sleeps here. */
		if (evt_wait(&e, K_MSEC(wait))) {
			handle(&e);
		}
		wdt_kick();
		apply(band_tick(&band, battery_usb(), k_uptime_get_32()));
		if (radio_retry_at != 0 && k_uptime_get() >= radio_retry_at) {
			restart();
		}
		if (cell_empty >= 2U && !take_live && !recorder_busy() && !radio_connected()) {
			switch_off();
		}
		if (!recorder_busy()) {
			take_over();
			if (!resetting) {
				recall_check();
				daily_check();
			}
		}
		/* A clean start once the notes are erased and the button let go, lest
		 * the next boot take it for a new note */
		if (reset_reboot_at != 0 && !button_down() &&
		    (reset_erased || k_uptime_get() >= reset_reboot_at)) {
			restart();
		}
		clock_process();
		if (!resetting) {
			name_flush();
		}
		led_follow();
	}
	return 0;
}
