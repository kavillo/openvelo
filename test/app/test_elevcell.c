/* The elevation cell as LVGL objects: texts in every language and unit whole and apart, the views, the place of the dot, what is
 * drawn again, no route to follow. Route and altitudes are made up here. SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fields.h"
#include "ov_cell.h"
#include "ov_elevcell.h"
#include "ov_ridden.h"
#include "ov_ride.h"
#include "ov_store.h"
#include "ov_tr.h"
#include "ov_ui_priv.h"
#include "theme.h"
#include "tracklog.h"
#include "ui_fonts.h"

ov_theme_mode_t ov_ui_theme_mode_now(void) { return OV_THEME_DAY; }
void ov_ui_zoom(int delta) { (void)delta; }
const lv_font_t *ov_ui_font(const lv_font_t *font) { return ui_font(font); }
const char *ov_ui_tr(const char *italian) { return ov_tr(italian); }
static bool s_imperial;
bool ov_ui_imperial(void) { return s_imperial; }
int ov_ui_hour(int hour) { return hour; }
int64_t esp_timer_get_time(void) { return 0; }
double units_conv(const char *unit, double v) { return !s_imperial ? v : !strcmp(unit, "km") ? v * 0.621371 : v * 3.28084; }
const char *units_label(const char *unit) { return !s_imperial ? unit : !strcmp(unit, "km") ? "mi" : "ft"; }
const char *field_name(field_id_t id) { (void)id; return tr("Elevation"); }

static int s_up = -1, s_down = -1, s_saves;
static char s_saved = '1';
int tracklog_ascent_m(void) { return s_up; }
int tracklog_descent_m(void) { return s_down; }
size_t ov_store_load(const char *n, void *d, size_t z) { (void)n; (void)z; *(char *)d = s_saved; return 1; }
bool ov_store_save_cache(const char *n, const void *d, size_t z) { (void)n; (void)z; s_saved = *(const char *)d; s_saves++; return true; }

/* 40 km up at 7 %, 5 km down, and so on */
static int s_asked;
static bool at(void *ctx, uint32_t cm, ov_point_t *out)
{
    (void)ctx;
    s_asked++;
    memset(out, 0, sizeof *out);
    out->elevation_cm = cm / 1000000 % 2 ? 100000 - (int32_t)(cm % 1000000 / 100 * 7) : 30000 + (int32_t)(cm % 1000000 / 100 * 7);
    return true;
}
static bool climb(void *ctx, uint32_t i, ovr_climb_t *out)
{
    (void)ctx;
    memset(out, 0, sizeof *out);
    out->start_distance_cm = i * 2000000;
    out->end_distance_cm = i * 2000000 + 1000000;
    out->average_gradient = 700;
    return true;
}
static ov_track_t s_route = { .total_cm = 4000000, .climb_count = 2, .at = at, .climb = climb, .max_elevation_cm = 100000 };
static bool s_on, s_have, s_back;
static float s_along;
static uint32_t s_gen;
const ov_track_t *ov_ride_profile_track(float *along, const char **why, uint32_t *gen)
{
    *along = s_along; *gen = s_gen;
    *why = !s_have ? "Nessun percorso" : "Fuori percorso";
    return s_have && s_on ? &s_route : NULL;
}
bool ov_ride_has_route(void) { return s_have; }
bool ov_ride_backwards(void) { return s_back; }

static int s_bad;
#define CHECK(c) do { if (!(c)) { s_bad++; printf("line %d: %s\n", __LINE__, #c); } } while (0)
static uint16_t s_px[240 * 32], s_screen[320][240];
static int s_flushed;
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    const uint16_t *p = (const uint16_t *)px;
    for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) s_screen[y][x] = *p++;
    s_flushed++;
    lv_display_flush_ready(d);
}
static uint16_t rgb(uint32_t hex) { return lv_color_to_u16(lv_color_hex(hex)); }
static bool hidden(lv_obj_t *o) { return lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }
static bool shows(lv_obj_t *l, const char *t) { return !strcmp(lv_label_get_text(l), t); }
static int right(lv_obj_t *o) { return lv_obj_get_x(o) + lv_obj_get_width(o); }
static int dot(int top, int base)   /* the column with the line under the rider */
{
    for (int c = 0; c <= 108; c++) {
        bool all = true;
        for (int y = base; y > base - 6 && y > top; y--) all &= s_screen[y][12 + 2 * c] == rgb(ov_palette()->text);
        if (all) return c;
    }
    return -1;
}

int main(void)
{
    lv_init();
    ui_fonts_init();
    lv_display_t *d = lv_display_create(240, 320);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_px, NULL, sizeof s_px, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    theme_init(THEME_LIGHT);
    ov_style_init();

    static const int k_h[] = { 175, 115 };   /* 2x3, 2x2 */
    for (int s = 0; s < 2; s++) for (int night = 0; night < 2; night++) {
        int h = k_h[s], base = h - 25;
        theme_set(night ? THEME_DARK : THEME_LIGHT);
        ov_style_set_night(night);
        /* every text of every view, long numbers: whole, on its line, apart from its neighbours */
        for (int lang = 0; lang < LANG_COUNT; lang++) for (int imp = 0; imp < 2; imp++) for (int route = 0; route < 2; route++) {
            l10n_set((language_t)lang);
            s_imperial = imp;
            s_have = s_on = route;
            s_route.total_cm = 98765432;
            s_along = 0;
            s_up = 18888; s_down = 18888;
            ov_ridden_reset();
            if (!route) ov_ridden_add(988888, 100, true);
            lv_obj_t *o = ov_elevcell_create(lv_screen_active(), 240, h);
            lv_obj_t *name = lv_obj_get_child(o, 0), *what = lv_obj_get_child(o, 1), *up = lv_obj_get_child(o, 5), *down = lv_obj_get_child(o, 7);
            for (int v = 0; v < 3; v++) {
                lv_refr_now(d);
                if (!shows(name, tr("Elevation"))) { s_bad++; printf("cut, %s: %s | %s\n", l10n_name((language_t)lang), lv_label_get_text(name), lv_label_get_text(what)); }
                CHECK(right(name) < lv_obj_get_x(what) && right(what) <= 240 - CELL_PAD_H && lv_obj_get_x(what) > 90);
                CHECK(right(up) + 20 < lv_obj_get_x(down) && right(down) <= 240 - CELL_PAD_H && lv_obj_get_y(up) + lv_obj_get_height(up) <= h);
                ov_elevcell_tap(o);
            }
            lv_obj_delete(o);
        }
        l10n_set(LANG_IT);
        s_imperial = false;
        s_route.total_cm = 4000000;

        /* nothing to draw: a message, "--", and a tap does nothing */
        s_up = s_down = -1;
        s_have = true; s_on = false;
        ov_ridden_reset();
        s_on = true;
        lv_obj_t *o = ov_elevcell_create(lv_screen_active(), 240, h);
        lv_obj_t *what = lv_obj_get_child(o, 1), *graph = lv_obj_get_child(o, 2), *msg = lv_obj_get_child(o, 3), *up = lv_obj_get_child(o, 5), *down = lv_obj_get_child(o, 7);
        while (s_saved != '0') ov_elevcell_tap(o);
        s_on = false;
        ov_elevcell_update(o);
        CHECK(!hidden(msg) && hidden(graph) && shows(msg, "Fuori percorso") && shows(up, "--") && shows(down, "--") && shows(what, ""));
        int saves = s_saves;
        ov_elevcell_tap(o);
        CHECK(s_saves == saves);

        /* the whole route: climbs in the colour of 7 %, the rest grey; drawn again only when the dot moves a column */
        s_on = true;
        s_up = 640; s_down = 410;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(hidden(msg) && !hidden(graph) && shows(what, "percorso 40.0 km") && shows(up, "640 m") && shows(down, "410 m"));
        CHECK(s_screen[base][12 + 2 * 10] == rgb(ov_palette()->grade[2]) && s_screen[base][12 + 2 * 40] != rgb(ov_palette()->grade[2]) && s_screen[base][12 + 2 * 60] == rgb(ov_palette()->grade[2]));
        CHECK(dot(30, base) == 0);
        s_flushed = s_asked = 0;
        s_along = 100;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(!s_flushed && !s_asked);
        s_along = 20000;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(s_flushed && !s_asked && dot(30, base) == 54);   /* the dot moves, the route is not read again */
        CHECK(s_screen[base][12 + 2 * 10] != rgb(ov_palette()->grade[2]));   /* ridden: faded */

        /* the next km: the dot a tenth from the left; near the end it goes on to the right edge */
        ov_elevcell_tap(o);
        lv_refr_now(d);
        CHECK(s_saved == '1' && shows(what, "prossimo 1 km") && dot(30, base) == 10);
        CHECK(s_screen[base][12 + 2 * 60] == rgb(ov_palette()->grade[2]));   /* up at 7 % */
        s_along = 12000;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(s_screen[base][12 + 2 * 60] == rgb(ov_palette()->grade[0]));   /* down */
        ov_elevcell_tap(o);
        lv_refr_now(d);
        CHECK(s_saved == '2' && shows(what, "prossimi 150 m") && dot(30, base) == 10);
        s_along = 40000;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(dot(30, base) >= 107);
        s_along = 0;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(dot(30, base) == 0);

        /* the other way along the route: what comes next is not ahead; the ride so far, also off the route and with no elevations */
        for (int m = 0; m <= 3000; m += 5) ov_ridden_add(m, 100 + m * 0.05f, true);
        s_back = true;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(shows(what, "ultimi 150 m") && dot(30, base) >= 107 && s_screen[base][12 + 2 * 60] == rgb(ov_palette()->grade[1]));
        ov_elevcell_tap(o);
        CHECK(shows(what, "percorso 40.0 km"));          /* all of the route: right in both ways */
        s_back = false;
        s_on = false;
        ov_elevcell_update(o);
        CHECK(shows(what, "percorsi 3.0 km"));
        s_on = true;
        s_route.max_elevation_cm = OV_ELE_UNKNOWN;
        ov_elevcell_update(o);
        CHECK(shows(what, "percorsi 3.0 km"));
        s_route.max_elevation_cm = 100000;
        /* a route shorter than the view: all of it */
        s_route.total_cm = 60000;   /* 600 m */
        s_gen++;
        s_along = 300;
        ov_elevcell_tap(o);
        lv_refr_now(d);
        CHECK(shows(what, "prossimo 1 km") && dot(30, base) == 54);
        s_route.total_cm = 4000000;
        s_gen++;
        s_have = s_on = false;
        s_along = 0;
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(shows(what, "ultimo 1 km") && dot(30, base) >= 107);
        ov_ridden_reset();
        for (int m = 0; m <= 600; m += 5) ov_ridden_add(m, 100 + m * 0.05f, true);
        ov_elevcell_update(o);
        lv_refr_now(d);
        CHECK(dot(30, base) == 65);   /* 600 m of the km */
        s_imperial = true;
        ov_elevcell_update(o);
        CHECK(shows(what, "ultimo 1 mi"));
        ov_elevcell_tap(o);
        CHECK(shows(what, "ultimi 500 ft"));
        s_imperial = false;
        lv_obj_delete(o);
    }
    lv_deinit();
    if (!s_bad) printf("test_elevcell: ok\n");
    return s_bad != 0;
}
