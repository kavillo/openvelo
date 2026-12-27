/* openvelo: the elevation of the ride so far, see ov_ridden.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "ov_ridden.h"

#define GRID_M 5
#define FINE_N (OV_RIDDEN_FINE_M / GRID_M + 12)   /* some more, for the edges */
#define ALL_N  512                                /* even */
#define UNIT   10                                 /* stored in 10 cm, from LOW up: 16 bits reach 6053 m */
#define LOW    (-500)
#define SMOOTH 0.3f                               /* weight of a new altitude: one a second, noise of a metre or more */

static uint16_t s_fine[FINE_N];   /* height at k * GRID_M, for the last FINE_N of the s_k known */
static uint16_t s_all[ALL_N];     /* the same at every s_every-th k, from the start */
static uint32_t s_k, s_every = 1;
static float s_dist, s_alt, s_shift;   /* the last altitude, smoothed; what is added to its source */
static bool s_have, s_baro;
static uint32_t s_version;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* The lock is held in all the static functions. */
static void clear(void)
{
    s_k = 0;
    s_every = 1;
    s_shift = 0;
    s_have = false;
    s_version++;
}

static void put(float alt)
{
    float v = (alt - LOW) * UNIT;
    uint16_t q = v > UINT16_MAX ? UINT16_MAX : v < 0 ? 0 : (uint16_t)lrintf(v);
    s_fine[s_k % FINE_N] = q;
    if (s_k % s_every == 0) {
        if (s_k / s_every == ALL_N) {   /* full: every second point goes */
            for (int i = 0; i < ALL_N / 2; i++) s_all[i] = s_all[2 * i];
            s_every *= 2;
        }
        s_all[s_k / s_every] = q;
    }
    s_k++;
}

static float height(float m)
{
    if (m >= s_dist) return s_alt;
    if (m < 0) m = 0;
    uint32_t k = (uint32_t)(m / GRID_M), every = 1;
    const uint16_t *at = s_fine;
    uint32_t size = FINE_N;
    if (k + FINE_N < s_k) {   /* no longer among the last ones */
        at = s_all;
        size = ALL_N;
        every = s_every;
    }
    uint32_t i = k / every;
    float m0 = (float)(i * every * GRID_M), a = (float)at[i % size] / UNIT + LOW;
    bool more = (i + 1) * every < s_k;
    float m1 = more ? (float)((i + 1) * every * GRID_M) : s_dist, b = more ? (float)at[(i + 1) % size] / UNIT + LOW : s_alt;
    return m1 > m0 ? a + (b - a) * (m - m0) / (m1 - m0) : b;
}

void ov_ridden_reset(void)
{
    portENTER_CRITICAL(&s_mux);
    clear();
    portEXIT_CRITICAL(&s_mux);
}

void ov_ridden_add(float dist_m, float alt_m, bool baro)
{
    if (!isfinite(dist_m) || !isfinite(alt_m) || dist_m < 0) return;
    portENTER_CRITICAL(&s_mux);
    if (s_have && dist_m < s_dist) clear();   /* the distance started again */
    if (!s_have) {
        while ((float)(s_k * GRID_M) <= dist_m) put(alt_m);   /* level up to the first altitude */
        s_alt = alt_m;
    } else {
        if (baro != s_baro) s_shift = s_alt - alt_m;
        float to = s_alt + (alt_m + s_shift - s_alt) * SMOOTH, run = dist_m - s_dist;
        for (float at; (at = (float)(s_k * GRID_M)) <= dist_m;) put(run > 0 ? s_alt + (to - s_alt) * (at - s_dist) / run : to);
        s_alt = to;
    }
    s_dist = dist_m;
    s_baro = baro;
    s_have = true;
    s_version++;
    portEXIT_CRITICAL(&s_mux);
}

bool ov_ridden_last(float *dist_m, uint32_t *version)
{
    portENTER_CRITICAL(&s_mux);
    bool have = s_have;
    *dist_m = have ? s_dist : 0;
    if (version) *version = s_version;
    portEXIT_CRITICAL(&s_mux);
    return have;
}

bool ov_ridden_read(float from_m, float step_m, int n, int32_t *ele_cm)
{
    portENTER_CRITICAL(&s_mux);
    bool have = s_have;
    for (int i = 0; have && i < n; i++) ele_cm[i] = (int32_t)lrintf(height(from_m + step_m * (float)i) * 100.0f);
    portEXIT_CRITICAL(&s_mux);
    return have;
}
