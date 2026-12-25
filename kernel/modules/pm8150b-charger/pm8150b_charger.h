/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _PM8150B_CHARGER_H
#define _PM8150B_CHARGER_H

#include <linux/types.h>

struct power_supply;

/*
 * Give the input over to the charge pump (SMB_EN high, this charger held at a
 * small input current) or take it back. Only possible on a PPS contract with
 * charging allowed and the battery in the fast charge temperature window; the
 * charger takes SMB_EN away by itself as soon as that no longer holds.
 */
int pm8150b_charger_select_cp(struct power_supply *psy, bool on);

#endif
