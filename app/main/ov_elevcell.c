/* openvelo: the elevation cell, see ov_elevcell.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl_compat.h"
#include "ov_elevcell.h"
#include "fields.h"
#include "ov_cell.h"
#include "ov_ride.h"
#include "ov_ridden.h"
#include "ov_store.h"
#include "ov_tr.h"
#include "ov_ui_priv.h"
#include "theme.h"
#include "tracklog.h"
#include "ui_fonts.h"
#include "units.h"

#define COLS_MAX 108
#define COL_W 2
#define FOOT_H 24
#define STRETCH_MAX 24
#define GREY 0xFF          /* a column without a gradient colour */
#define ALL_MIN_M 1000     /* the whole ride: the width stands for this at least */
#define MARK 10            /* side of the two arrows */

enum { VIEW_ALL, VIEW_FAR, VIEW_NEAR, VIEW_COUNT };
/* the height stands for this many cm at least: a flat road looks flat */
static const int32_t k_span_cm[VIEW_COUNT] = { 10000, 2000, 1000 };
/* columns with one gradient: 74 m and 33 m, over less the errors of the elevations are as large as the climb */
static const int k_stretch[VIEW_COUNT] = { 1, 8, STRETCH_MAX };

typedef struct {   /* what is on screen: drawn again when it changes */
    int view;
    bool route;
    uint32_t gen;               /* of the route, or of the altitudes ridden */
    int first, cols, done;      /* first column counted from the start; columns with something in them; the column of the dot */
    const ov_palette_t *colors;
    bool imperial;
} shown_t;

typedef struct {
    lv_obj_t *what, *graph, *msg, *name, *up, *down, *mark[2];
    int w, n;
    bool drawn;
    shown_t now;
    int32_t ele[COLS_MAX + 1];
    uint8_t band[COLS_MAX];
} elev_t;

static int s_view = -1;

static int view(void)
{
    char v;
    if (s_view < 0) s_view = ov_store_load("elevview", &v, 1) == 1 && v >= '0' && v < '0' + VIEW_COUNT ? v - '0' : VIEW_ALL;
    return s_view;
}

static void free_cb(lv_event_t *e) { free(lv_event_get_user_data(e)); }
static void ext_cb(lv_event_t *e) { lv_event_set_ext_draw_size(e, 6); }   /* the dot goes past the columns */

static void graph_draw_cb(lv_event_t *e)
{
    const elev_t *c = lv_event_get_user_data(e);
    if (!c->drawn) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target(e), &a);
    int32_t lo = c->ele[0], hi = c->ele[0];
    for (int i = 1; i <= c->now.cols; i++) {
        if (c->ele[i] < lo) lo = c->ele[i];
        if (c->ele[i] > hi) hi = c->ele[i];
    }
    double span = hi - lo > k_span_cm[c->now.view] ? hi - lo : k_span_cm[c->now.view];
    int room = lv_area_get_height(&a) - 14;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    for (int i = 0; i < c->now.cols; i++) {
        bool grey = c->band[i] == GREY, past = c->now.route && i < c->now.done;
        int h = 6 + (int)((c->ele[i] - lo) / span * room);
        dsc.bg_color = lv_color_hex(grey ? ov_palette()->muted : ov_palette()->grade[c->band[i]]);
        dsc.bg_opa = grey ? (past ? LV_OPA_20 : LV_OPA_50) : past ? LV_OPA_30 : LV_OPA_COVER;
        lv_area_t col = { a.x1 + COL_W * i, a.y2 - h + 1, a.x1 + COL_W * (i + 1) - 1, a.y2 };
        lv_draw_rect(layer, &dsc, &col);
    }
    ov_prof_line_draw(layer, &a, c->ele, c->now.cols, c->now.done, lo, span, room);
}

/* an arrow head, up or down, before the metres climbed and descended */
static void mark_draw_cb(lv_event_t *e)
{
    bool up = lv_event_get_user_data(e) != NULL;
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target(e), &a);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(ov_palette()->text);
    for (int i = 0; i < MARK / 2; i++) {   /* rows of 2 px, 2 to 10 wide */
        int y = up ? a.y1 + 2 * i : a.y2 - 2 * i - 1, mid = a.x1 + MARK / 2;
        lv_area_t row = { mid - i - 1, y, mid + i, y + 1 };
        lv_draw_rect(lv_event_get_layer(e), &dsc, &row);
    }
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_style_t *style)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, ui_font(font), 0);
    lv_obj_add_style(l, style, 0);
    lv_label_set_text(l, "");
    return l;
}

lv_obj_t *ov_elevcell_create(lv_obj_t *parent, int w, int h)
{
    lv_obj_t *o = ov_box(parent, 0, 0, w, h);
    elev_t *c = calloc(1, sizeof *c);
    if (!c) return o;
    lv_obj_set_user_data(o, c);
    lv_obj_add_event_cb(o, free_cb, LV_EVENT_DELETE, c);
    c->w = w;
    c->n = (w - 4) / COL_W > COLS_MAX ? COLS_MAX : (w - 4) / COL_W;
    c->name = label(o, &lv_font_montserrat_12, &theme_st_muted);
    lv_label_set_long_mode(c->name, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(c->name, CELL_PAD_H, CELL_PAD_V);
    lv_obj_set_size(c->name, w - 2 * CELL_PAD_H, lv_font_get_line_height(ui_font(&lv_font_montserrat_12)));
    lv_label_set_text(c->name, field_name(FIELD_ELEVATION));
    c->what = label(o, &lv_font_montserrat_12, &theme_st_text);
    c->graph = ov_box(o, (w - COL_W * c->n) / 2, CELL_NAME_H, COL_W * c->n, h - CELL_NAME_H - FOOT_H);
    lv_obj_add_event_cb(c->graph, graph_draw_cb, LV_EVENT_DRAW_MAIN, c);
    lv_obj_add_event_cb(c->graph, ext_cb, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    lv_obj_refresh_ext_draw_size(c->graph);
    c->msg = label(o, &lv_font_montserrat_20, &theme_st_text);
    lv_obj_set_width(c->msg, w - 8);
    lv_obj_set_style_text_align(c->msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(c->msg, LV_ALIGN_CENTER, 0, 0);
    for (int i = 0; i < 2; i++) {
        lv_obj_t **l = i ? &c->down : &c->up;
        c->mark[i] = ov_box(o, 0, h - 7 - MARK, MARK, MARK);
        lv_obj_add_event_cb(c->mark[i], mark_draw_cb, LV_EVENT_DRAW_MAIN, i ? NULL : o);
        *l = label(o, &lv_font_montserrat_14, &theme_st_text);
        lv_obj_set_y(*l, h - 4 - lv_font_get_line_height(ui_font(&lv_font_montserrat_14)));
    }
    ov_elevcell_update(o);
    return o;
}

static bool set_text(lv_obj_t *l, const char *t)
{
    if (!strcmp(lv_label_get_text(l), t)) return false;
    lv_label_set_text(l, t);
    return true;
}

static int text_width(const lv_obj_t *l, const lv_font_t *font)
{
    lv_point_t s;
    lv_text_get_size(&s, lv_label_get_text(l), ui_font(font), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return s.x;
}

/* the metres climbed on the left, those descended on the right */
static void totals(elev_t *c)
{
    char t[24];
    for (int i = 0; i < 2; i++) {
        int m = i ? tracklog_descent_m() : tracklog_ascent_m();
        if (m < 0) snprintf(t, sizeof t, "--");
        else snprintf(t, sizeof t, "%.0f %s", units_conv("m", m), tr(units_label("m")));
        lv_obj_t *l = i ? c->down : c->up;
        if (!set_text(l, t)) continue;
        int x = i ? c->w - CELL_PAD_H - text_width(l, &lv_font_montserrat_14) : CELL_PAD_H + MARK + 5;
        lv_obj_set_x(l, x);
        lv_obj_set_x(c->mark[i], x - MARK - 5);
    }
}

/* what the drawing shows, at the top on the right; the name takes the rest */
static void caption(elev_t *c, const char *t)
{
    if (!set_text(c->what, t)) return;
    int tw = text_width(c->what, &lv_font_montserrat_12);
    lv_obj_set_pos(c->what, c->w - CELL_PAD_H - tw, CELL_PAD_V);
    lv_obj_set_width(c->name, c->w - 2 * CELL_PAD_H - (tw ? tw + 8 : 0));
}

typedef struct { const ov_track_t *track; double col_m, end_m; } source_t;

/* elevation at the edges `from` .. `from + n - 1` of the columns, counted from the start */
static void read_edges(const source_t *s, int from, int n, int32_t *out)
{
    if (!s->track) {
        if (!ov_ridden_read((float)(from * s->col_m), (float)s->col_m, n, out)) memset(out, 0, (size_t)n * sizeof *out);
        return;
    }
    for (int i = 0; i < n; i++) {
        double cm = (from + i) * s->col_m * 100;
        ov_point_t q;
        bool ok = s->track->at(s->track->ctx, cm >= s->track->total_cm ? s->track->total_cm : (uint32_t)cm, &q);
        out[i] = ok && q.elevation_cm != OV_ELE_UNKNOWN ? q.elevation_cm : i ? out[i - 1] : 0;
    }
}

/* Colour of the average gradient, one for each stretch of columns. The stretches are counted from the start, so that they keep their
 * colour while the drawing moves. */
static void color_gradient(elev_t *c, const source_t *s)
{
    int32_t e[COLS_MAX + 3 * STRETCH_MAX + 1];
    int len = k_stretch[c->now.view], first = c->now.first, from = first / len * len, end = (first + c->n + len - 1) / len * len;
    if (from) from -= len;
    read_edges(s, from, end - from + 1, e);
    double last = s->end_m / s->col_m;                    /* the end, in columns */
    for (int k = from; k < end; k += len) {
        int a = k;
        double b = k + len < last ? k + len : last;
        if (b - a < len / 2 && a > from) a -= len;   /* too short to tell: with the one before */
        double run = (b - a) * s->col_m * 100;
        int band = run > 0 ? ov_grade_band((e[k + len - from] - e[a - from]) / run) : 0;
        for (int i = k - first; i < k - first + len; i++) if (i >= 0 && i < c->n) c->band[i] = (uint8_t)band;
    }
}

/* the whole route: the colour of the climbs, the steepest one of each column */
static void color_climbs(elev_t *c, const ov_track_t *t)
{
    memset(c->band, GREY, sizeof c->band);
    ovr_climb_t k;
    for (uint32_t i = 0; i < t->climb_count && t->climb(t->ctx, i, &k); i++) {
        if (k.end_distance_cm <= k.start_distance_cm) continue;
        uint8_t band = (uint8_t)ov_grade_band(k.average_gradient / 10000.0);
        int last = (int)((uint64_t)(k.end_distance_cm - 1) * (uint32_t)c->n / t->total_cm);
        for (int x = (int)((uint64_t)k.start_distance_cm * (uint32_t)c->n / t->total_cm); x <= last && x < c->n; x++)
            if (c->band[x] == GREY || c->band[x] < band) c->band[x] = band;
    }
}

void ov_elevcell_update(lv_obj_t *obj)
{
    elev_t *c = lv_obj_get_user_data(obj);
    if (!c) return;
    totals(c);
    float along, dist;
    const char *why;
    shown_t s = { .view = view(), .colors = ov_palette(), .imperial = !strcmp(units_label("km"), "mi") };
    const ov_track_t *t = ov_ride_profile_track(&along, &why, &s.gen);
    bool has_route = t || ov_ride_has_route();
    if (t && (t->max_elevation_cm == OV_ELE_UNKNOWN || !t->total_cm || (s.view && ov_ride_backwards()))) {
        t = NULL;   /* no elevations; or what is ahead of the rider is not what comes next on the route */
        why = "Quote assenti";
    }
    if (along < 0) along = 0;
    bool have = t || ov_ridden_last(&dist, &s.gen);
    if (lv_obj_has_flag(c->msg, LV_OBJ_FLAG_HIDDEN) != have) lv_obj_set_hidden(c->msg, have);   /* only when it changes: it draws the cell again */
    if (lv_obj_has_flag(c->graph, LV_OBJ_FLAG_HIDDEN) == have) lv_obj_set_hidden(c->graph, !have);
    if (!have) {
        c->drawn = false;
        caption(c, "");
        set_text(c->msg, ov_tr(has_route ? why : "Quote assenti"));
        return;
    }
    bool near = s.view == VIEW_NEAR;
    int many = !near ? 1 : s.imperial ? 500 : 150;        /* feet or metres; else one mile or km */
    double window = near ? (s.imperial ? 152.4 : 150.0) : s.imperial ? 1609.344 : 1000.0;
    source_t src = { .track = t, .end_m = t ? t->total_cm / 100.0 : dist };
    double len = s.view ? window : src.end_m;
    s.route = t != NULL;
    if (t && len > src.end_m) len = src.end_m;            /* a shorter route: all of it */
    if (!t && !s.view && len < ALL_MIN_M) len = ALL_MIN_M;
    src.col_m = len / c->n;
    if (t) {
        double at = along < src.end_m ? along : src.end_m;
        int here = (int)(at / src.col_m), last = (int)ceil((src.end_m - len) / src.col_m - 1e-6);
        s.first = here - c->n / 10;                       /* the dot near the left edge, the road ahead on its right */
        if (s.first > last) s.first = last;
        if (s.first < 0) s.first = 0;
        s.cols = c->n;
        s.done = here - s.first > c->n ? c->n : here - s.first;
    } else {
        int here = (int)ceil(src.end_m / src.col_m - 1e-6);
        s.first = here > c->n ? here - c->n : 0;
        s.cols = s.done = here - s.first;                 /* the dot at the end of what was ridden */
    }
    char text[48];
    if (s.view) snprintf(text, sizeof text, ov_tr(t ? (many > 1 ? "prossimi %d %s" : "prossimo %d %s") : many > 1 ? "ultimi %d %s" : "ultimo %d %s"), many, tr(units_label(near ? "m" : "km")));
    else snprintf(text, sizeof text, ov_tr(t ? "percorso %.1f %s" : "percorsi %.1f %s"), units_conv("km", src.end_m / 1000), tr(units_label("km")));
    caption(c, text);
    if (c->drawn && s.view == c->now.view && s.route == c->now.route && s.gen == c->now.gen && s.first == c->now.first && s.cols == c->now.cols
        && s.done == c->now.done && s.colors == c->now.colors && s.imperial == c->now.imperial) return;
    /* a route moves its dot more often than its columns */
    if (!c->drawn || !t || s.view != c->now.view || !c->now.route || s.gen != c->now.gen || s.first != c->now.first || s.imperial != c->now.imperial) {
        c->now = s;
        read_edges(&src, s.first, c->n + 1, c->ele);
        if (s.view) color_gradient(c, &src);
        else if (t) color_climbs(c, t);
        else memset(c->band, GREY, sizeof c->band);
    }
    c->now = s;
    c->drawn = true;
    lv_obj_invalidate(c->graph);
}

void ov_elevcell_tap(lv_obj_t *obj)
{
    elev_t *c = lv_obj_get_user_data(obj);
    if (!c || !c->drawn) return;   /* a message: nothing to see closer */
    s_view = (view() + 1) % VIEW_COUNT;
    char v = (char)('0' + s_view);
    ov_store_save_cache("elevview", &v, 1);
    ov_elevcell_update(obj);
}
