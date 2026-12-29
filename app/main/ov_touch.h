/* openvelo: a touch that scrolls a list, or stops it, is not a tap on a row. SPDX-License-Identifier: GPL-3.0-or-later
 * LVGL calls it a scroll only after 10 px, and a touch that stops a moving list is a tap for it. Works for every list. */
#pragma once
#include <stdbool.h>
#include "lvgl.h"

void ov_touch_init(lv_indev_t *indev);
void ov_touch_read(lv_indev_t *indev, bool pressed);   /* from the read callback of the touch, at every reading */
