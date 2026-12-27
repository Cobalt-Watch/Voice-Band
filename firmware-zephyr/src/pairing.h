/*
 * Copyright (c) 2026 COBALT Technologies
 * SPDX-License-Identifier: Apache-2.0
 *
 * The pairing of the band. The watch shows a code to type on the phone; the
 * band has no screen, so its pairing asks for none (Just Works, LE Secure
 * Connections only: the link is encrypted, the phone is not authenticated).
 * What protects it instead: a phone may pair only while the band holds no
 * bond, and the band only advertises then for 2 min 10 after a press or the
 * boot, the LED breathing white. One phone; the reset (band.h) forgets it.
 */

#ifndef VOICE_BAND_PAIRING_H
#define VOICE_BAND_PAIRING_H

#include <stdbool.h>

/* EVT_PAIRING: `arg` says what */
#define PAIRING_BONDED 1U
#define PAIRING_FAILED 2U

/* After bt_enable() and the load of the settings */
int pairing_init(void);

bool pairing_bonded(void);

/* The reset: the bond forgotten. False if the host refused. */
bool pairing_reset(void);

#endif /* VOICE_BAND_PAIRING_H */
