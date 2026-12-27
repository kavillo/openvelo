/* openvelo: connects the paired sensors and, once per power on, says which activities the sensors found belong to
 * (ov_senslink.h, ov_sensfind.h). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ov_sensfind.h"

void ov_sensrun_start(void);   /* main task, when the nRF takes connections: opens a channel for every kind of paired sensor */
void ov_sensrun_tick(void);    /* main task, once a second */

/* The next four with the LVGL lock held. */
void ov_sensrun_pair(uint8_t type, uint16_t num, uint8_t trans);   /* a sensor just added to the list */
void ov_sensrun_forget(int idx);                                   /* removes it from the list, with its activity */
/* The activities to offer: 0 = none (or not yet). The answer is given once, then it is 0 until the next power on. */
int ov_sensrun_take(uint8_t acts[OV_FIND_MAX]);
/* The rider chose this one: its sensor gets the channel, if both bikes answered. */
void ov_sensrun_chose(int act);
