/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The pairing of the band, see pairing.h. The Bluetooth host calls from its
 * own threads: this file notes and posts EVT_PAIRING, the event loop acts.
 */

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/logging/log.h>

#include "events.h"
#include "pairing.h"

LOG_MODULE_REGISTER(band_pairing, LOG_LEVEL_INF);

static atomic_t bonded;

static enum bt_security_err pairing_accept(struct bt_conn *conn,
					   const struct bt_conn_pairing_feat *const feat)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(feat);
	if (atomic_get(&bonded) != 0) {
		LOG_WRN("pairing refused: a phone holds the bond (reset to change it)");
		return BT_SECURITY_ERR_PAIR_NOT_ALLOWED;
	}
	return BT_SECURITY_ERR_SUCCESS;
}

static void complete(struct bt_conn *conn, bool is_bonded)
{
	ARG_UNUSED(conn);
	if (is_bonded) {
		atomic_set(&bonded, 1);
		(void)evt_post(EVT_PAIRING, PAIRING_BONDED, 0, 0);
	}
}

static void failed(struct bt_conn *conn, enum bt_security_err reason)
{
	ARG_UNUSED(conn);
	LOG_WRN("pairing failed (%d)", reason);
	/* A stranger refused on a band that has its phone: not worth a light */
	if (atomic_get(&bonded) == 0) {
		(void)evt_post(EVT_PAIRING, PAIRING_FAILED, (uint16_t)reason, 0);
	}
}

/* No callback that shows or asks for a code: the host then says it has neither
 * screen nor keyboard, which makes Just Works */
static const struct bt_conn_auth_cb auth_cb = {
	.pairing_accept = pairing_accept,
};

static struct bt_conn_auth_info_cb auth_info_cb = {
	.pairing_complete = complete,
	.pairing_failed = failed,
};

static void count_bond(const struct bt_bond_info *info, void *user_data)
{
	ARG_UNUSED(info);
	(*(unsigned int *)user_data)++;
}

int pairing_init(void)
{
	unsigned int bonds = 0;
	int err;

	bt_foreach_bond(BT_ID_DEFAULT, count_bond, &bonds);
	atomic_set(&bonded, bonds > 0 ? 1 : 0);
	err = bt_conn_auth_cb_register(&auth_cb);
	return err ? err : bt_conn_auth_info_cb_register(&auth_info_cb);
}

bool pairing_bonded(void)
{
	return atomic_get(&bonded) != 0;
}

bool pairing_reset(void)
{
	const int err = bt_unpair(BT_ID_DEFAULT, NULL);

	if (err) {
		LOG_ERR("bond not forgotten (%d)", err);
		return false;
	}
	atomic_set(&bonded, 0);
	return true;
}
