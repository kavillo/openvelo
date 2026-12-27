/* openvelo: the elevation cell of a data page (FIELD_ELEVATION). On a route: its elevation and a dot where the rider is. Without a
 * route, away from it or with a route that has no elevations: the elevation ridden so far. Under it the metres climbed and
 * descended in the ride. A tap changes the view: all of it, 1 km, 150 m (1 mile, 500 feet); ahead on a route, else the last ones.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "lvgl.h"

lv_obj_t *ov_elevcell_create(lv_obj_t *parent, int w, int h);
void ov_elevcell_update(lv_obj_t *obj);
void ov_elevcell_tap(lv_obj_t *obj);   /* the next view; it is remembered, also after power off */
