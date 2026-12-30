/* openvelo: Home page and status bar (design canvas 09/12/2026). SPDX-License-Identifier: GPL-3.0-or-later
 * Memory: about 50 LVGL objects, icons are alpha masks in flash (ov_icons.c). No animation timers:
 * only a 1 s clock timer and redraws caused by touch scrolling. */
#include <stdio.h>
#include <string.h>
#include "esp_app_desc.h"
#include "ui.h"
#include "units.h"
#include "ov_goal.h"
#include "board.h"
#include "config.h"
#include "ov_bt.h"
#include "ov_conn.h"
#include "ov_fonts.h"
#include "ov_home.h"
#include "ov_net.h"
#include "ov_style.h"
#include "ov_pages.h"
#include "ride.h"
#include "ov_totals.h"
#include "ov_icons.h"
#include "ov_profile.h"
#include "ov_bikes.h"
#include "fields.h"
#include "theme.h"
#include "ui_fonts.h"
#include "ov_tr.h"

#define BAR_H 28
#define BAR_FONT (&lv_font_montserrat_14)   /* one size for all; with everything on the bar is about full: 240 px */
#define BAR_GAP 4                          /* between the items */
#define BAR_GAP_IN 3                       /* between an icon and its number */
#define ROWS 5
#define TILE_H 44
#define TOP_H 34    /* the greeting and the totals */

static ov_home_cb_t s_cb;
static lv_obj_t *s_rec_dot, *s_lock;
static int s_rec_state;   /* 0 off, 1 recording, 2 paused: the colour is applied again when the theme changes */
static lv_obj_t *s_bar, *s_time, *s_temp, *s_gps, *s_sens, *s_sens_n, *s_bt, *s_wifi, *s_bat_box, *s_bat_fill, *s_bat_pct, *s_bat_bolt, *s_bat_halo;
static lv_obj_t *s_page, *s_hero, *s_big, *s_name, *s_bike, *s_tile[ROWS];   /* Home: the activity in use, all over the screen */
static lv_obj_t *s_greet, *s_km, *s_km_u, *s_min, *s_min_u;
static bool s_on_home;   /* Home is the page shown (there may be pages of ov_pages over it) */
static int s_gps_state = 2, s_live;
static uint8_t s_pct = 100;

/* Card colours: road blue, gravel orange, MTB green, trekking yellow (canvas), then red, purple, teal, grey. */
static const struct { uint32_t bg; bool dark_text; } k_color[OV_COLORS] = {
    { 0x1A5FDB, false }, { 0xBF531C, false }, { 0x1F7F43, false }, { 0xE3BC1B, true },
    { 0xC9353C, false }, { 0x7A4BC2, false }, { 0x0E7C8C, false }, { 0x4A5560, false },
};
static const lv_image_dsc_t *const k_icon[OV_TYPES] = { &ov_icon_road_30, &ov_icon_gravel_30, &ov_icon_mtb_30, &ov_icon_trek_30 };

uint32_t ov_home_profile_color(int i, bool *dark_text)
{
    if (i < 0 || i >= OV_COLORS) i = 0;
    if (dark_text) *dark_text = k_color[i].dark_text;
    return k_color[i].bg;
}

const lv_image_dsc_t *ov_home_profile_icon(int i) {
    return k_icon[i >= 0 && i < OV_TYPES ? i : 0];
}

/* 17 px, for the small tile in the lists; 96 px, the big shape on the activity card */
static const lv_image_dsc_t *const k_icon_small[OV_TYPES] = { &ov_icon_road_17, &ov_icon_gravel_17, &ov_icon_mtb_17, &ov_icon_trek_17 };
static const lv_image_dsc_t *const k_icon_big[OV_TYPES] = { &ov_icon_road_96, &ov_icon_gravel_96, &ov_icon_mtb_96, &ov_icon_trek_96 };

const lv_image_dsc_t *ov_home_profile_icon_small(int i) {
    return k_icon_small[i >= 0 && i < OV_TYPES ? i : 0];
}

static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);   /* clickable only where asked */
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, lv_style_t *style)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, ui_font(font), 0);
    lv_obj_add_style(l, style, 0);
    return l;
}

static lv_obj_t *icon(lv_obj_t *parent, const lv_image_dsc_t *dsc, lv_color_t c)
{
    lv_obj_t *i = lv_image_create(parent);
    lv_image_set_src(i, dsc);
    lv_obj_set_style_image_recolor(i, c, 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    return i;
}

/* the colour of the activity in use, and what is written on it */
static lv_color_t home_bg(lv_color_t *fg)
{
    bool dark;
    uint32_t c = ov_home_profile_color(ov_profile(ov_profile_current())->color, &dark);
    if (fg) *fg = dark ? lv_color_hex(0x14181D) : lv_color_white();
    return lv_color_hex(c);
}

/* The status bar takes the colour of the activity on Home only: every other page has the colours of the theme. */
static bool bar_tinted(void) { return s_on_home && !ov_pages_active() && !ui_summary_active(); }

typedef struct { lv_color_t bg, fg, muted; } bar_look_t;
static bar_look_t bar_look(void)
{
    const theme_colors_t *c = theme_colors();
    bar_look_t b = { c->bg, c->fg, c->muted };
    if (bar_tinted()) {
        b.bg = home_bg(&b.fg);
        b.muted = lv_color_mix(b.fg, b.bg, LV_OPA_60);
    }
    return b;
}

static lv_color_t green(void) { return theme_status(TS_GREEN); }

/* ---- status bar ----------------------------------------------------------- */

static void clock_refresh(void)
{
    char buf[24];
    field_value(FIELD_TIME_OF_DAY, buf, sizeof buf);
    char *sec = strrchr(buf, ':');
    if (sec) *sec = 0;   /* HH:MM */
    if (strcmp(lv_label_get_text(s_time), buf)) lv_label_set_text(s_time, buf);
}

static theme_id_t s_theme_seen = (theme_id_t)-1;

static void conn_refresh(bool force);

static void clock_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!lv_obj_is_visible(s_time)) return;
    clock_refresh();
    conn_refresh(false);
    if (theme_current() != s_theme_seen) ov_home_theme();   /* auto theme or menu changed it */
}

static void bolt_apply(void);
static void rec_colors(void)
{
    if (!s_rec_dot || !s_rec_state) return;
    lv_color_t c = s_rec_state == 1 ? theme_status(TS_RED) : theme_status(TS_AMBER);
    lv_obj_set_style_bg_color(s_rec_dot, c, 0);
}

static void shown(lv_obj_t *o, bool on)
{
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

/* Bluetooth and Wi-Fi: hidden = switch off, grey = nothing connected (Wi-Fi barred = off for the ride), Wi-Fi arcs = signal. Touches the bar only on a change. */
static void conn_refresh(bool force)
{
    static ov_conn_t bt_seen, wifi_seen;
    const app_cfg_t *cfg = config_get();
    const bar_look_t c = bar_look();
    ov_conn_t bt = ov_conn_bt(ov_bt_available() && cfg->bt_on), wifi = ov_conn_wifi(cfg->wifi_on, ride_mode() != RIDE_IDLE && !ov_net_in_use());
    if (force || bt != bt_seen) {
        shown(s_bt, bt != OV_CONN_OFF);
        lv_obj_set_style_image_recolor(s_bt, bt == OV_CONN_IDLE ? c.muted : c.fg, 0);
    }
    if (force || wifi != wifi_seen) {
        shown(s_wifi, wifi != OV_CONN_OFF);
        lv_image_set_src(s_wifi, wifi == OV_CONN_LOW ? &ov_icon_wifi_low_bar : wifi == OV_CONN_MID ? &ov_icon_wifi_mid_bar :
                         wifi == OV_CONN_RIDE ? &ov_icon_wifi_off_bar : &ov_icon_wifi_bar);
        lv_obj_set_style_image_recolor(s_wifi, wifi == OV_CONN_IDLE || wifi == OV_CONN_RIDE ? c.muted : c.fg, 0);
    }
    bt_seen = bt;
    wifi_seen = wifi;
}

/* the colour of a text of the bar: its themed style, or on Home the one of the activity */
static void bar_text(lv_obj_t *l, bool tinted, lv_color_t c)
{
    if (tinted) lv_obj_set_style_text_color(l, c, 0);
    else lv_obj_remove_local_style_prop(l, LV_STYLE_TEXT_COLOR, 0);
}

static void bar_colors(void)
{
    if (!s_bar) return;
    const bar_look_t c = bar_look();
    const bool tinted = bar_tinted();   /* green, amber and red cannot be told apart on every colour: there the icons are full or faded */
    if (tinted) lv_obj_set_style_bg_color(s_bar, c.bg, 0);
    else lv_obj_remove_local_style_prop(s_bar, LV_STYLE_BG_COLOR, 0);
    bar_text(s_time, tinted, c.fg);
    bar_text(s_sens_n, tinted, c.fg);
    bar_text(s_bat_pct, tinted, c.fg);
    bar_text(s_temp, tinted, c.fg);
    rec_colors();
    lv_obj_set_style_image_recolor(s_sens, s_live ? c.fg : c.muted, 0);
    conn_refresh(true);
    lv_obj_set_style_image_recolor(s_lock, c.fg, 0);
    lv_color_t gps = s_gps_state == 2 ? green() : s_gps_state == 1 ? theme_status(TS_AMBER) : c.muted;
    lv_obj_set_style_image_recolor(s_gps, !tinted ? gps : s_gps_state == 2 ? c.fg : c.muted, 0);
    lv_obj_set_style_border_color(s_bat_box, c.fg, 0);
    lv_color_t bc = s_pct <= 10 ? theme_status(TS_RED) : s_pct <= 20 ? theme_status(TS_AMBER) : green();
    lv_obj_set_style_bg_color(s_bat_fill, tinted ? c.fg : bc, 0);
    bolt_apply();
}

/* what the user chose to see (Impostazioni > Schermo > Barra di stato); clock, recording and lock always */
void ov_bar_apply(void)
{
    if (!s_bar) return;
    uint8_t hide = config_get()->bar_hide;
    shown(s_temp, !(hide & BAR_HIDE_TEMP));
    shown(s_gps, !(hide & BAR_HIDE_GPS));
    shown(lv_obj_get_parent(s_sens), !(hide & BAR_HIDE_SENSORS));
    conn_refresh(true);
    shown(s_bat_pct, !(hide & BAR_HIDE_BATPCT));
}

/* a swipe down that starts on the bar opens the control centre */
static void bar_pull_cb(lv_event_t *e)
{
    static int32_t from = -1;
    lv_point_t p;
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_indev_get_point(in, &p);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) { from = p.y; return; }
    if (from < 0 || p.y - from < 30) return;
    from = -1;
    lv_indev_wait_release(in);
    ov_pages_open_control_center();
}

static void bar_build(lv_obj_t *page)
{
    lv_obj_t *bar = plain(page);
    s_bar = bar;
    lv_obj_add_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bar, bar_pull_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(bar, bar_pull_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_set_size(bar, LCD_H_RES, BAR_H);
    lv_obj_add_style(bar, &theme_st_bg, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(bar, 6, 0);
    lv_obj_set_style_pad_column(bar, BAR_GAP, 0);

    s_time = text(bar, BAR_FONT, &theme_st_text);
    lv_label_set_text(s_time, "--:--");
    s_temp = text(bar, BAR_FONT, &theme_st_text);
    lv_label_set_text(s_temp, "");
    lv_obj_set_style_margin_left(s_temp, BAR_GAP, 0);   /* same size and colour as the time: a little further away */
    s_rec_dot = plain(bar);   /* recording: red dot, amber when paused (no ride time: it does not fit) */
    lv_obj_set_size(s_rec_dot, 8, 8);
    lv_obj_set_style_radius(s_rec_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_rec_dot, theme_status(TS_RED), 0);
    lv_obj_set_style_bg_opa(s_rec_dot, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_rec_dot, LV_OBJ_FLAG_HIDDEN);
    s_lock = icon(bar, &ov_icon_lock_bar, theme_colors()->fg);   /* touch locked */
    lv_obj_add_flag(s_lock, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *sp = plain(bar);
    lv_obj_set_size(sp, 1, 1);
    lv_obj_set_flex_grow(sp, 1);

    /* the icons that come and go are first, so that the others stay where they are */
    s_wifi = icon(bar, &ov_icon_wifi_bar, theme_colors()->fg);
    lv_obj_add_flag(s_wifi, LV_OBJ_FLAG_HIDDEN);    /* shown by conn_refresh() while the Wi-Fi switch is on */
    s_bt = icon(bar, &ov_icon_bt_bar, theme_colors()->fg);
    lv_obj_add_flag(s_bt, LV_OBJ_FLAG_HIDDEN);      /* shown by conn_refresh() while Bluetooth is on */
    lv_obj_t *sg = plain(bar);   /* sensor icon + count */
    lv_obj_set_size(sg, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sg, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sg, BAR_GAP_IN, 0);
    s_sens = icon(sg, &ov_icon_sens_bar, theme_colors()->fg);
    s_sens_n = text(sg, BAR_FONT, &theme_st_text);
    lv_label_set_text(s_sens_n, "0");
    s_gps = icon(bar, &ov_icon_gps_bar, theme_colors()->muted);

    lv_obj_t *bt = plain(bar);   /* battery: outline, fill, percentage (no sign: it does not fit) */
    lv_obj_set_size(bt, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bt, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bt, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bt, BAR_GAP_IN, 0);
    s_bat_box = plain(bt);
    lv_obj_set_size(s_bat_box, 18, 10);
    lv_obj_set_style_border_width(s_bat_box, 1, 0);
    lv_obj_set_style_radius(s_bat_box, 3, 0);
    lv_obj_set_style_pad_all(s_bat_box, 1, 0);
    s_bat_fill = plain(s_bat_box);
    lv_obj_set_size(s_bat_fill, 14, 6);
    lv_obj_set_style_bg_opa(s_bat_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_bat_fill, 1, 0);
    /* charging: a whole bolt over the icon, it may stick out of the box (children of the box are clipped, so these belong
     * to the row); a halo in the bar colour under it keeps it readable on the fill and outside */
    s_bat_halo = lv_image_create(bt);
    s_bat_bolt = lv_image_create(bt);
    lv_image_set_src(s_bat_halo, &ov_icon_bolt_halo_14);
    lv_image_set_src(s_bat_bolt, &ov_icon_bolt_14);
    lv_obj_t *bolts[] = { s_bat_halo, s_bat_bolt };
    for (int i = 0; i < 2; i++) {
        lv_obj_add_flag(bolts[i], LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor_opa(bolts[i], LV_OPA_COVER, 0);
    }
    s_bat_pct = text(bt, BAR_FONT, &theme_st_text);
    lv_label_set_text(s_bat_pct, "--");
    bar_colors();
    ov_bar_apply();
    lv_timer_create(clock_timer_cb, 1000, NULL);
    clock_refresh();
}

void ov_bar_show(bool on)
{
    if (!s_bar) return;
    if (on) lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    ov_bar_tint();
}

void ov_bar_set_home(bool on) { s_on_home = on; }

/* called often (a page opens or closes): colours are set again only when something changed */
void ov_bar_tint(void)
{
    static int seen = -1;
    if (!s_bar) return;
    int now = bar_tinted() ? ov_profile(ov_profile_current())->color : OV_COLORS;
    if (now == seen) return;
    seen = now;
    bar_colors();
}

void ov_bar_set_lock(bool on)
{
    if (!s_lock) return;
    if (on) lv_obj_remove_flag(s_lock, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_lock, LV_OBJ_FLAG_HIDDEN);
}

void ov_bar_set_rec(int state)   /* 0 off, 1 recording (red), 2 paused (orange) */
{
    if (!s_rec_dot) return;
    s_rec_state = state;
    if (state) {
        rec_colors();
        lv_obj_remove_flag(s_rec_dot, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_rec_dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static bool s_charging;
static void bolt_apply(void)
{
    if (!s_bat_bolt) return;
    const bar_look_t c = bar_look();
    shown(s_bat_halo, s_charging);
    shown(s_bat_bolt, s_charging);
    lv_obj_set_style_image_recolor(s_bat_halo, c.bg, 0);
    lv_obj_set_style_image_recolor(s_bat_bolt, c.fg, 0);
    lv_obj_update_layout(s_bat_box);
    lv_obj_align_to(s_bat_halo, s_bat_box, LV_ALIGN_CENTER, 0, 0);
    lv_obj_align_to(s_bat_bolt, s_bat_box, LV_ALIGN_CENTER, 0, 0);
}

void ov_bar_set_charging(bool on)
{
    s_charging = on;
    bolt_apply();
}

void ov_bar_set_battery(uint8_t pct)
{
    if (!s_bat_pct) return;
    if (pct > 100) pct = 100;
    s_pct = pct;
    lv_label_set_text_fmt(s_bat_pct, "%u", pct);
    lv_obj_set_width(s_bat_fill, pct ? 1 + pct * 13 / 100 : 0);
    bar_colors();
}

void ov_bar_set_temp(int16_t c100)
{
    if (!s_temp) return;
    lv_label_set_text_fmt(s_temp, "%d\xC2\xB0", (c100 + (c100 < 0 ? -50 : 50)) / 100);
}

void ov_bar_set_gps(int state)
{
    if (!s_gps) return;
    s_gps_state = state;
    bar_colors();
}

void ov_bar_set_sensors(int live)
{
    if (!s_sens_n) return;
    lv_label_set_text_fmt(s_sens_n, "%d", live);
    if (live == s_live) return;
    s_live = live;
    const bar_look_t c = bar_look();
    lv_obj_set_style_image_recolor(s_sens, live ? c.fg : c.muted, 0);
}

/* ---- home ------------------------------------------------------------------ */

/* A finger that moved is a swipe, not a tap, wherever it is lifted. The object touched first keeps the touch (PRESS_LOCK, the
 * default), so where it began is known. */
static lv_point_t s_press;
static void press_cb(lv_event_t *e)
{
    (void)e;
    if (lv_indev_active()) lv_indev_get_point(lv_indev_active(), &s_press);
}

static bool swiped(void)
{
    lv_point_t p;
    if (!lv_indev_active()) return false;
    lv_indev_get_point(lv_indev_active(), &p);
    return LV_ABS(p.x - s_press.x) > 20 || LV_ABS(p.y - s_press.y) > 20;
}

static void touchable(lv_obj_t *o)
{
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, press_cb, LV_EVENT_PRESSED, NULL);
}

/* A short tap opens the activity in use, a long press the list to choose another. The activity never changes by a swipe:
 * a row of cards that did so took a scroll made by the program for one by the rider, and the ride went on as another activity. */
static void hero_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (swiped()) return;
    if (code == LV_EVENT_SHORT_CLICKED && s_cb.on_activity) s_cb.on_activity(ov_profile_current());
    else if (code == LV_EVENT_LONG_PRESSED && s_cb.on_choose) {
        s_cb.on_choose();
        if (lv_indev_active()) lv_indev_wait_release(lv_indev_active());   /* the list opens under the finger: lifting it is not a tap on a card */
    }
}

static void tile_cb(lv_event_t *e)
{
    if (!swiped() && s_cb.on_row) s_cb.on_row((int)(intptr_t)lv_event_get_user_data(e));
}

/* the activity in use: colours, icon, name, bike */
static void hero_refresh(void)
{
    if (!s_hero) return;
    const ov_profile_t *a = ov_profile(ov_profile_current());
    lv_color_t fg, bg = home_bg(&fg);
    const bool dark = lv_color_eq(fg, lv_color_white()) == false;   /* dark text: a light colour */
    lv_obj_set_style_bg_color(s_page, bg, 0);
    lv_obj_t *const txt[] = { s_greet, s_km, s_km_u, s_min, s_min_u, s_name, s_bike };
    for (size_t i = 0; i < sizeof txt / sizeof txt[0]; i++) lv_obj_set_style_text_color(txt[i], fg, 0);
    lv_image_set_src(s_big, k_icon_big[a->icon < OV_TYPES ? a->icon : 0]);
    lv_obj_set_style_image_recolor(s_big, fg, 0);
    lv_label_set_text(s_name, a->name);
    const ov_bike_t *b = ov_bike(ov_bikes_find(a->bike));
    (lv_label_set_text)(s_bike, b ? b->name : "");   /* the name as it is, not translated */
    for (int i = 0; i < ROWS; i++) {
        lv_obj_set_style_bg_color(s_tile[i], dark ? lv_color_white() : lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_tile[i], dark ? LV_OPA_40 : LV_OPA_20, 0);
        lv_obj_set_style_bg_opa(s_tile[i], dark ? LV_OPA_70 : LV_OPA_40, LV_STATE_PRESSED);
        lv_obj_set_style_image_recolor(lv_obj_get_child(s_tile[i], 0), fg, 0);
    }
}

/* the activity in use, the greeting with the rider's name ("Ciao!" when there is none), the totals */
void ov_home_refresh(void)
{
    ov_totals_update();   /* a ride may have just ended or been deleted */
    hero_refresh();
    ov_bar_tint();
    if (!s_greet) return;
    char hi[CFG_NAME_LEN + 16];
    if (config_get()->name[0]) snprintf(hi, sizeof hi, ov_tr("Ciao %s!"), config_get()->name);
    else snprintf(hi, sizeof hi, "%s", ov_tr("Ciao!"));
    if (strcmp(lv_label_get_text(s_greet), hi)) (lv_label_set_text)(s_greet, hi);   /* the name: as it is */
}

static lv_obj_t *home_text(lv_obj_t *parent, const lv_font_t *font)   /* its colour comes from hero_refresh() */
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, ui_font(font), 0);
    return l;
}

static lv_obj_t *home_line(lv_obj_t *parent, const lv_font_t *font)   /* in the middle, on one line */
{
    lv_obj_t *l = home_text(parent, font);
    lv_obj_set_width(l, LV_PCT(100));
    lv_obj_set_height(l, lv_font_get_line_height(ui_font(font)));
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    return l;
}

void ov_home_build(lv_obj_t *page, const ov_home_cb_t *cb)
{
    s_cb = *cb;
    s_page = page;

    /* greeting and totals */
    lv_obj_t *top = plain(page);
    lv_obj_set_pos(top, 0, BAR_H);
    lv_obj_set_size(top, LCD_H_RES, TOP_H);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_hor(top, PAD_H_S, 0);
    lv_obj_set_style_pad_column(top, GAP_XS, 0);
    s_greet = home_text(top, &lv_font_montserrat_18);
    lv_label_set_long_mode(s_greet, LV_LABEL_LONG_DOT);
    lv_obj_set_height(s_greet, lv_font_get_line_height(ui_font(&lv_font_montserrat_18)));
    lv_obj_set_flex_grow(s_greet, 1);
    s_km = home_text(top, &lv_font_montserrat_18);
    s_km_u = home_text(top, &lv_font_montserrat_12);
    s_min = home_text(top, &lv_font_montserrat_18);
    s_min_u = home_text(top, &lv_font_montserrat_12);
    lv_obj_set_style_pad_left(s_min, 4, 0);
    lv_label_set_text(s_min_u, "min");
    ov_home_set_totals(0, 0);

    /* the activity in use: it fills what is left */
    s_hero = plain(page);
    lv_obj_set_pos(s_hero, 0, BAR_H + TOP_H);
    lv_obj_set_size(s_hero, LCD_H_RES, LCD_V_RES - BAR_H - TOP_H - TILE_H - 2 * 10);
    lv_obj_set_flex_flow(s_hero, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(s_hero, PAD_H_S, 0);
    lv_obj_set_style_pad_row(s_hero, GAP_XS, 0);
    lv_obj_set_style_opa(s_hero, LV_OPA_70, LV_STATE_PRESSED);
    touchable(s_hero);
    lv_obj_add_event_cb(s_hero, hero_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(s_hero, hero_cb, LV_EVENT_LONG_PRESSED, NULL);
    s_big = icon(s_hero, k_icon_big[0], lv_color_white());
    s_name = home_line(s_hero, &lv_font_montserrat_28);
    s_bike = home_line(s_hero, &lv_font_montserrat_14);

    /* Sensori, Percorsi, Allenamento, Storico, Impostazioni */
    static const lv_image_dsc_t *const ic[ROWS] = { &ov_icon_sens_22, &ov_icon_route_22, &ov_icon_goal_17, &ov_icon_clock_17, &ov_icon_gear_17 };
    lv_obj_t *row = plain(page);
    lv_obj_set_pos(row, 0, LCD_V_RES - TILE_H - 10);
    lv_obj_set_size(row, LCD_H_RES, TILE_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_hor(row, PAD_H_S, 0);
    lv_obj_set_style_pad_column(row, 5, 0);
    for (int i = 0; i < ROWS; i++) {
        lv_obj_t *t = s_tile[i] = plain(row);
        lv_obj_set_size(t, 1, TILE_H);
        lv_obj_set_flex_grow(t, 1);
        lv_obj_set_style_radius(t, R_BOX, 0);
        lv_obj_t *im = icon(t, ic[i], lv_color_white());
        lv_obj_center(im);
        if (ic[i]->header.w < 22) lv_image_set_scale(im, 256 * 22 / ic[i]->header.w);   /* as big as the others */
        touchable(t);
        lv_obj_add_event_cb(t, tile_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    s_on_home = true;
    bar_build(lv_layer_top());   /* one bar over everything that is created before the menus; hidden by ov_bar_show() */
    ov_home_refresh();
}

static uint32_t s_total_km, s_total_min;

void ov_home_set_totals(uint32_t km, uint32_t minutes)
{
    if (!s_km) return;
    s_total_km = km;
    s_total_min = minutes;
    lv_label_set_text_fmt(s_km, "%lu", (unsigned long)units_conv("km", km));
    lv_label_set_text(s_km_u, units_label("km"));
    lv_label_set_text_fmt(s_min, "%lu", (unsigned long)minutes);
}

void ov_home_units(void) { ov_home_set_totals(s_total_km, s_total_min); }

/* Home itself has the colours of the activity, by day and by night: only the bar over the other pages follows the theme */
void ov_home_theme(void)
{
    if (!s_bar) return;
    s_theme_seen = theme_current();
    bar_colors();
}
