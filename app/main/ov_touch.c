/* openvelo: see ov_touch.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_touch.h"

#define MOVED_PX 5   /* up or down on a list: more than this is no tap */

static bool s_down, s_stopped;
static const lv_obj_t *s_moving;   /* the list that still moved when the finger came down; only compared, never used */
static int32_t s_y;

/* the finger is on a list that is longer than its space */
static bool on_list(const lv_obj_t *o)
{
    for (; o; o = lv_obj_get_parent(o))
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) && (lv_obj_get_scroll_dir(o) & LV_DIR_VER) &&
            lv_obj_get_scroll_top(o) + lv_obj_get_scroll_bottom(o) > 0) return true;
    return false;
}

/* The input device has these events before the object: stop_processing keeps them from it. The scrolling goes on as usual. */
static void event_cb(lv_event_t *e)
{
    lv_indev_t *in = lv_event_get_current_target(e);
    const lv_obj_t *o = lv_event_get_param(e);
    lv_point_t p;
    lv_indev_get_point(in, &p);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_y = p.y;
        s_stopped = false;   /* a button outside the moving list is a button */
        for (const lv_obj_t *a = o; a && s_moving; a = lv_obj_get_parent(a)) s_stopped |= a == s_moving;
        s_moving = NULL;
        return;
    }
    if (s_stopped || (LV_ABS(p.y - s_y) > MOVED_PX && on_list(o))) lv_indev_stop_processing(in);
}

void ov_touch_read(lv_indev_t *indev, bool pressed)
{
    if (pressed && !s_down) s_moving = lv_indev_get_scroll_obj(indev);   /* LVGL forgets it before it sends PRESSED */
    s_down = pressed;
}

void ov_touch_init(lv_indev_t *indev)
{
    static const lv_event_code_t code[] = { LV_EVENT_PRESSED, LV_EVENT_SHORT_CLICKED, LV_EVENT_CLICKED, LV_EVENT_LONG_PRESSED, LV_EVENT_LONG_PRESSED_REPEAT };
    for (size_t i = 0; i < sizeof code / sizeof code[0]; i++) lv_indev_add_event_cb(indev, event_cb, code[i], NULL);
}
