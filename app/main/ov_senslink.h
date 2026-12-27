/* openvelo: which activity a paired sensor belongs to, and how long the unit waits for the sensors after it is turned
 * on before it offers that activity (ov_sensrun.h). Both are the rider's choice and optional.
 * Stored in the two-slot state "senslink". SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_SENSLINK_WAIT_DEF 30    /* seconds after power on */
#define OV_SENSLINK_WAIT_MAX 120

const char *ov_senslink_get(uint8_t type, uint16_t num);             /* id of the activity (ov_profile_t.id), "" = none */
bool ov_senslink_set(uint8_t type, uint16_t num, const char *id);    /* "" or NULL: none. false: not saved */
int ov_senslink_act(uint8_t type, uint16_t num);                     /* its index now; -1: none, deleted or not shown on Home */
int ov_senslink_wait(void);                                          /* seconds, 0 = never ask */
void ov_senslink_set_wait(int seconds);
