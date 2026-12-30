/* openvelo: see ov_live.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include "ov_live.h"

static uint8_t *put(uint8_t *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++) *p++ = (uint8_t)(v >> (8 * i));
    return p;
}

static uint32_t upto(float v, uint32_t most) { return !(v > 0) ? 0 : v >= (float)most ? most : (uint32_t)lroundf(v); }
static uint32_t known(int v, uint32_t none) { return v < 0 ? none : (uint32_t)v >= none ? none - 1 : (uint32_t)v; }

void ov_live_pack(uint8_t out[OV_LIVE_SIZE], const ov_live_t *l)
{
    bool pos = l->pos && fabs(l->lat) <= 90 && fabs(l->lon) <= 180;
    bool alt = l->has_alt && l->alt_m > -1000 && l->alt_m < 20000;
    uint8_t *p = out;
    *p++ = 1;                                                       /* version of these bytes */
    *p++ = l->state;
    p = put(p, l->now, 4);
    p = put(p, l->start, 4);
    p = put(p, pos ? (uint32_t)(int32_t)lround(l->lat * 1e7) : 0x7fffffffu, 4);
    p = put(p, pos ? (uint32_t)(int32_t)lround(l->lon * 1e7) : 0x7fffffffu, 4);
    p = put(p, alt ? (uint32_t)(int32_t)lroundf(l->alt_m) : 0x7fffu, 2);
    p = put(p, upto(l->kmh * 100, 0xfffe), 2);
    p = put(p, upto(l->metres, 0x7fffffff), 4);
    p = put(p, l->moving_s, 4);
    p = put(p, known(l->ascent_m, 0xffff), 2);
    p = put(p, known(l->power, 0xffff), 2);
    p = put(p, known(l->hr, 0xff), 1);
    p = put(p, known(l->cadence, 0xff), 1);
    while (p < out + OV_LIVE_SIZE) *p++ = 0;
}

void ov_live_ask(ov_live_clock_t *c, uint8_t every_s) { *c = (ov_live_clock_t){ .on = true, .every_s = every_s }; }

bool ov_live_due(const ov_live_clock_t *c, uint8_t state, uint32_t now_ms)
{
    if (!c->on) return false;
    if (!c->told || state != c->state) return true;
    if (!c->every_s || state == OV_LIVE_IDLE) return false;
    uint32_t every = state == OV_LIVE_PAUSED && c->every_s < OV_LIVE_PAUSED_S ? OV_LIVE_PAUSED_S : c->every_s;
    return now_ms - c->sent_ms >= every * 1000u - 100u;             /* asked about once a second: not a whole second late */
}

void ov_live_sent(ov_live_clock_t *c, uint8_t state, uint32_t now_ms)
{
    c->told = true;
    c->state = state;
    c->sent_ms = now_ms;
}
