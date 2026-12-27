/* openvelo: the elevation of the ride so far against the distance ridden, for the elevation cell (ov_elevcell.c).
 * Plain C, fixed memory: the last 5 km every 10 m, the whole ride in at most 512 points. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_RIDDEN_FINE_M 5000   /* this much of the end is kept every 10 m */

void ov_ridden_reset(void);     /* a new ride */
/* One altitude `dist_m` metres after the start; the distance never goes back in a ride. `baro`: from the air pressure, else from
 * the satellites. The two can be many metres apart: when the source changes the line goes on from the height it had. */
void ov_ridden_add(float dist_m, float alt_m, bool baro);

/* Distance of the last altitude; false without one. `version` (may be NULL) changes with every new altitude and at a reset. */
bool ov_ridden_last(float *dist_m, uint32_t *version);
/* Elevation in cm at `n` places, the first at `from_m`, `step_m` apart; past the last altitude it stays level. False without one.
 * All of them from any task. */
bool ov_ridden_read(float from_m, float step_m, int n, int32_t *ele_cm);
