/* Host test of app/main/ov_live.c: the bytes for the phone app, and when they are sent. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "ov_live.h"

static uint32_t get(const uint8_t *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i); return v; }

int main(void)
{
    uint8_t m[OV_LIVE_SIZE];
    ov_live_t l = { .state = OV_LIVE_RIDING, .now = 1798700005, .start = 1798700000, .pos = true, .lat = 45.694, .lon = -9.66, .has_alt = true, .alt_m = -3.4f,
                    .kmh = 27.35f, .metres = 12345.4f, .moving_s = 1800, .ascent_m = 250, .hr = 141, .power = 210, .cadence = 88 };
    ov_live_pack(m, &l);
    assert(m[0] == 1 && m[1] == 1 && get(m + 2, 4) == 1798700005 && get(m + 6, 4) == 1798700000);
    assert((int32_t)get(m + 10, 4) == 456940000 && (int32_t)get(m + 14, 4) == -96600000 && (int16_t)get(m + 18, 2) == -3);
    assert(get(m + 20, 2) == 2735 && get(m + 22, 4) == 12345 && get(m + 26, 4) == 1800 && get(m + 30, 2) == 250);
    assert(get(m + 32, 2) == 210 && m[34] == 141 && m[35] == 88 && get(m + 36, 4) == 0);

    l = (ov_live_t){ .state = OV_LIVE_IDLE, .kmh = NAN, .metres = -1, .ascent_m = -1, .hr = -1, .power = -1, .cadence = -1 };   /* nothing known */
    ov_live_pack(m, &l);
    assert(get(m + 10, 4) == 0x7fffffff && get(m + 14, 4) == 0x7fffffff && get(m + 18, 2) == 0x7fff && get(m + 20, 2) == 0 && get(m + 22, 4) == 0);
    assert(get(m + 30, 2) == 0xffff && get(m + 32, 2) == 0xffff && m[34] == 0xff && m[35] == 0xff);
    l.hr = 300; l.pos = true; l.lat = 91;                           /* out of range */
    ov_live_pack(m, &l);
    assert(m[34] == 0xfe && get(m + 10, 4) == 0x7fffffff);

    ov_live_clock_t c = { 0 };
    assert(!ov_live_due(&c, OV_LIVE_RIDING, 0));                    /* nobody asked */
    ov_live_ask(&c, 5);
    assert(ov_live_due(&c, OV_LIVE_IDLE, 1000));                    /* the first answer, at once */
    ov_live_sent(&c, OV_LIVE_IDLE, 1000);
    assert(!ov_live_due(&c, OV_LIVE_IDLE, 900000));                 /* no ride: silent */
    assert(ov_live_due(&c, OV_LIVE_RIDING, 900000));
    ov_live_sent(&c, OV_LIVE_RIDING, 900000);
    assert(!ov_live_due(&c, OV_LIVE_RIDING, 904000) && ov_live_due(&c, OV_LIVE_RIDING, 904950));
    assert(ov_live_due(&c, OV_LIVE_PAUSED, 901000));                /* a pause is told at once, then seldom */
    ov_live_sent(&c, OV_LIVE_PAUSED, 901000);
    assert(!ov_live_due(&c, OV_LIVE_PAUSED, 920000) && ov_live_due(&c, OV_LIVE_PAUSED, 931000));
    ov_live_ask(&c, 0);                                             /* only start, pause and end */
    ov_live_sent(&c, OV_LIVE_RIDING, 0xffffff00u);
    assert(!ov_live_due(&c, OV_LIVE_RIDING, 100000) && ov_live_due(&c, OV_LIVE_IDLE, 100000));
    ov_live_ask(&c, 5);
    ov_live_sent(&c, OV_LIVE_RIDING, 0xffffff00u);                  /* the clock goes round */
    assert(!ov_live_due(&c, OV_LIVE_RIDING, 100) && ov_live_due(&c, OV_LIVE_RIDING, 5000));
    puts("test_ov_live: ok");
    return 0;
}
