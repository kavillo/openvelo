/* Host test of app/main/ov_ridden.c: the elevation against the distance ridden. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "ov_ridden.h"

static float hill(float m) { return 500 + 300 * sinf(m / 4000); }
static bool near_cm(int32_t cm, float m, float tol) { return fabsf(cm / 100.0f - m) <= tol; }

int main(void)
{
    int32_t e[600];
    float d;
    uint32_t v0, v1;
    ov_ridden_reset();
    assert(!ov_ridden_last(&d, &v0) && d == 0 && !ov_ridden_read(0, 10, 2, e));

    /* the first altitude comes late: level until there; past the last one level too */
    ov_ridden_add(95, 200, true);
    assert(ov_ridden_last(&d, &v1) && d == 95 && v1 != v0);
    assert(ov_ridden_read(0, 50, 4, e) && e[0] == 20000 && e[1] == 20000 && e[2] == 20000 && e[3] == 20000);
    for (int i = 0; i < 40; i++) ov_ridden_add(95, 210, true);      /* standing still: the height follows, no new place */
    assert(ov_ridden_read(95, 10, 1, e) && near_cm(e[0], 210, 0.1f));

    /* a long gap: a straight line */
    ov_ridden_reset();
    ov_ridden_add(0, 100, true);
    ov_ridden_add(1000, 200, true);                                  /* smoothed: 130 */
    assert(ov_ridden_read(0, 500, 3, e) && near_cm(e[0], 100, .3f) && near_cm(e[1], 115, .3f) && near_cm(e[2], 130, .3f));

    /* pressure and satellites 80 m apart: no step when the source changes, either way */
    ov_ridden_reset();
    for (int i = 0; i <= 100; i++) ov_ridden_add(i * 8.0f, i > 30 && i < 60 ? 380 : 300, !(i > 30 && i < 60));
    assert(ov_ridden_read(0, 10, 81, e));
    for (int i = 0; i <= 80; i++) assert(near_cm(e[i], 300, 0.5f));

    /* 250 km: the whole ride from the start, the last 2 km in detail */
    ov_ridden_reset();
    for (float m = 0; m <= 250000; m += 8) ov_ridden_add(m, hill(m), true);
    assert(ov_ridden_last(&d, NULL) && d > 249990);
    assert(ov_ridden_read(0, d / 108, 109, e));
    for (int i = 0; i <= 108; i++) assert(near_cm(e[i], hill(d / 108 * i), 6));
    assert(ov_ridden_read(d - OV_RIDDEN_FINE_M - 40, 5, 409, e));
    for (int i = 0; i < 409; i++) assert(near_cm(e[i], hill(d - OV_RIDDEN_FINE_M - 40 + 5 * i), 2.5f));   /* 2 s behind */

    /* at every length of the ride, everywhere */
    ov_ridden_reset();
    for (float m = 0; m <= 60000; m += 11) {
        ov_ridden_add(m, hill(m), true);
        if ((int)(m / 11) % 37) continue;
        assert(ov_ridden_read(0, m / 108, 109, e));
        for (int i = 0; i <= 108; i++) assert(near_cm(e[i], hill(m / 108 * i), 4));
    }

    /* the last 150 m: a small rise of 1 m has its shape; the heights that can be stored, below the sea and high */
    ov_ridden_reset();
    for (float m = 0; m <= 3000; m += 2) ov_ridden_add(m, 100 + (m > 2900 ? (m - 2900) * 0.01f : 0), true);
    assert(ov_ridden_read(2850, 10, 16, e));
    for (int i = 0; i < 16; i++) assert(near_cm(e[i], 100 + (i > 5 ? (i - 5) * 0.1f : 0), 0.12f));
    for (int k = 0; k < 2; k++) {
        ov_ridden_reset();
        for (int m = 0; m <= 100; m++) ov_ridden_add(m, k ? 5900 : -420, true);
        assert(ov_ridden_read(0, 10, 10, e) && near_cm(e[5], k ? 5900 : -420, 0.1f));
    }

    /* the distance starts again: a new ride; values that are not numbers are left out */
    ov_ridden_add(5, 50, true);
    assert(ov_ridden_last(&d, NULL) && d == 5 && ov_ridden_read(0, 5, 2, e) && near_cm(e[0], 50, .3f));
    ov_ridden_add(NAN, 50, true); ov_ridden_add(6, NAN, true); ov_ridden_add(-1, 50, true);
    assert(ov_ridden_last(&d, NULL) && d == 5);
    puts("test_ov_ridden: ok");
    return 0;
}
