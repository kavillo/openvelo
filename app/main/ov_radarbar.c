/* openvelo: see ov_radarbar.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "esp_timer.h"
#include "lvgl.h"
#include "lvgl_compat.h"
#include "ant.h"
#include "board.h"
#include "config.h"
#include "ov_beep.h"
#include "ov_radar.h"
#include "ov_radarbar.h"
#include "ov_store.h"
#include "theme.h"

#define BAR_Y   30                            /* under the status bar */
#define BAR_H   (LCD_V_RES - BAR_Y - 6)       /* over the progress line of the route */
#define BAR_W   16
#define DOT     12
#define FAR_M   160.0f                        /* the bottom of the bar; a car farther away stays there */
#define STORE_NAME "radar"

typedef struct { uint8_t version, mute; } state_t;
static state_t s_state = { .version = 1 };
static bool s_loaded;

static bool load(void)
{
    if (s_loaded) return true;
    state_t t;
    bool failed;
    size_t n = ov_store_load_checked(STORE_NAME, &t, sizeof t, &failed);
    if (failed) return false;
    if (n == sizeof t && t.version == 1) s_state = t;
    s_loaded = true;
    return true;
}

bool ov_radarbar_sound(void) { load(); return !s_state.mute; }

bool ov_radarbar_set_sound(bool on)
{
    state_t t = { .version = 1, .mute = !on };
    if (!load() || !ov_store_save(STORE_NAME, &t, sizeof t)) return false;
    s_state = t;
    return true;
}

static lv_obj_t *s_bar, *s_dot[OV_RADAR_CARS], *s_line, *s_mark;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static bool paired(void)
{
    const app_cfg_t *c = config_get();
    for (int i = 0; i < c->nsensors && i < CFG_MAX_SENSORS; i++) if (c->sensors[i].dev_type == ANT_DEV_RADAR) return true;
    return false;
}

static lv_obj_t *box(lv_obj_t *parent, int w, int h, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);   /* a touch goes to the page below */
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void build(void)
{
    s_bar = box(lv_layer_top(), BAR_W, BAR_H, 4);
    lv_obj_set_pos(s_bar, LCD_H_RES - BAR_W, BAR_Y);
    lv_obj_add_style(s_bar, &theme_st_panel, 0);
    lv_obj_set_style_border_width(s_bar, 1, 0);
    for (int i = 0; i < OV_RADAR_CARS; i++) {
        s_dot[i] = box(s_bar, DOT, DOT, LV_RADIUS_CIRCLE);
        lv_obj_set_style_border_width(s_dot[i], 1, 0);   /* two cars close together stay two */
    }
    s_line = box(lv_layer_top(), 3, BAR_H, 0);
    lv_obj_set_pos(s_line, LCD_H_RES - 3, BAR_Y);
    s_mark = box(lv_layer_top(), BAR_W, 24, 4);
    lv_obj_set_pos(s_mark, LCD_H_RES - BAR_W, BAR_Y);
    lv_obj_t *l = lv_label_create(s_mark);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, "!");
    lv_obj_center(l);
}

static void to_front(lv_obj_t *o)
{
    if (lv_obj_get_index(o) != (int32_t)lv_obj_get_child_count(lv_obj_get_parent(o)) - 1) lv_obj_move_foreground(o);
}

static void show_one(lv_obj_t *which)         /* NULL: nothing */
{
    lv_obj_t *all[] = { s_bar, s_line, s_mark };
    for (int i = 0; i < 3; i++)
        if (lv_obj_has_flag(all[i], LV_OBJ_FLAG_HIDDEN) != (all[i] != which)) lv_obj_set_hidden(all[i], all[i] != which);
}

void ov_radarbar_tick(bool ride, bool show, bool front)
{
    static ov_radar_alert_t alert;
    ov_radar_t r;
    ov_radar_state_t st = paired() ? ov_radar_get(&r, now_ms()) : OV_RADAR_NEVER;
    if (!ride) alert = (ov_radar_alert_t){ 0 };
    else {
        int tone = st == OV_RADAR_NEVER ? 0 : ov_radar_alert(&alert, st, &r, now_ms());
        if (tone && ov_radarbar_sound()) ov_beep_alert(tone == 2 ? OV_TONE_CALL : OV_TONE_NOTICE);
    }
    if (!ride || !show || st == OV_RADAR_NEVER) {
        if (s_bar) show_one(NULL);
        return;
    }
    if (!s_bar) build();
    lv_obj_t *which = st != OV_RADAR_OK ? s_mark : r.n ? s_bar : s_line;
    if (which == s_line) lv_obj_set_style_bg_color(s_line, theme_status(TS_GREEN), 0);
    if (which == s_mark) lv_obj_set_style_bg_color(s_mark, theme_status(TS_RED), 0);
    if (which == s_bar) {
        for (int i = 0; i < OV_RADAR_CARS; i++) {
            lv_obj_t *d = s_dot[OV_RADAR_CARS - 1 - i];   /* the nearest is drawn last, over the others */
            lv_obj_set_hidden(d, i >= r.n);
            if (i >= r.n) continue;
            float m = r.car[i].range_m < FAR_M ? r.car[i].range_m : FAR_M;
            lv_obj_set_pos(d, (BAR_W - 2 - DOT) / 2, 2 + (int)(m / FAR_M * (BAR_H - 2 - DOT - 4)));
            lv_obj_set_style_bg_color(d, theme_status(r.car[i].fast ? TS_RED : TS_AMBER), 0);
            lv_obj_set_style_border_color(d, theme_colors()->panel, 0);
        }
    }
    show_one(which);
    if (front && which != s_line) to_front(which);        /* a warning strip or a turn card opened later must not cover the cars */
}

const char *ov_radarbar_warning(void)
{
    ov_radar_t r;
    ov_radar_state_t st = paired() ? ov_radar_get(&r, now_ms()) : OV_RADAR_NEVER;
    return st == OV_RADAR_ERROR ? "Errore radar" : st == OV_RADAR_LOST ? "Radar senza dati" : NULL;
}
