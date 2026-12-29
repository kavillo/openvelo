/* openvelo: cars behind, from an ANT+ bike radar (device type 40). SPDX-License-Identifier: GPL-3.0-or-later
 * Written from the ANT+ Bike Radar device profile, Rev 2.1. Not yet tried with a radar on a device.
 * ant.c gives every page to ov_radar_page() (receiver task); the screen asks with ov_radar_get(). An empty list means
 * "no car" only with OV_RADAR_OK: with every other state nothing is known about the road. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_RADAR_CARS     8
#define OV_RADAR_STALE_MS 2000   /* no target page for this long: nothing is known (section 6.4.1 of the profile) */

typedef enum {
    OV_RADAR_NEVER,              /* no radar heard since the power on */
    OV_RADAR_OK,
    OV_RADAR_LOST,               /* heard before; silent now, switching off, or it asked to clear the list */
    OV_RADAR_ERROR,              /* the radar says that it is in error */
} ov_radar_state_t;

typedef struct {
    bool fast;                   /* "vehicle fast approach" */
    float range_m;               /* steps of 3.125 m, up to 196.875 */
    float closing_ms;            /* speed relative to the rider, steps of 3.04 m/s */
} ov_radar_car_t;

typedef struct {
    int n;
    ov_radar_car_t car[OV_RADAR_CARS];   /* the nearest first */
} ov_radar_t;

void ov_radar_page(const uint8_t page[8], uint32_t now_ms);
void ov_radar_reset(void);       /* another radar, or none */
ov_radar_state_t ov_radar_get(ov_radar_t *out, uint32_t now_ms);

/* Which tone now: 0 none, 1 a car comes (none was there), 2 a fast one comes. Zero the struct to start. */
typedef struct { uint8_t level; uint32_t any_ms, fast_ms; } ov_radar_alert_t;
int ov_radar_alert(ov_radar_alert_t *a, ov_radar_state_t st, const ov_radar_t *r, uint32_t now_ms);
