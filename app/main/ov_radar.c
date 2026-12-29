/* openvelo: see ov_radar.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ov_radar.h"

#define PAGE_STATUS    0x01
#define PAGE_TARGETS_A 0x30      /* cars 1-4 */
#define PAGE_TARGETS_B 0x31      /* cars 5-8, sent only when there are more than four */
#define PAGE_ERROR     0x57
#define STALE_B_MS     1000      /* B alternates with A at 8 Hz: silent for this long, there are four or fewer */
#define REARM_MS       2000      /* a car missing for less than this is the same car */

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static struct {
    bool seen, valid, error, down;               /* down: it said that it is switching off */
    uint32_t target_ms, b_ms, down_ms;
    uint8_t a[8], b[8];                          /* the last page of each kind; threat byte 0 = no car */
} s;

void ov_radar_page(const uint8_t p[8], uint32_t now)
{
    taskENTER_CRITICAL(&s_mux);
    if (s.down && now - s.down_ms >= OV_RADAR_STALE_MS) s.down = false;
    switch (p[0]) {
    case PAGE_TARGETS_A:
    case PAGE_TARGETS_B:
        s.seen = true;
        if (s.down) break;                       /* these go on while it switches off: not to be shown any more */
        if (!s.valid) s.a[1] = s.b[1] = 0;       /* nothing of before the silence */
        memcpy(p[0] == PAGE_TARGETS_A ? s.a : s.b, p, 8);
        if (p[0] == PAGE_TARGETS_B) s.b_ms = now;
        s.target_ms = now;
        s.valid = true;
        s.error = false;
        break;
    case PAGE_ERROR:
        s.seen = s.error = true;
        s.valid = false;
        s.target_ms = now;
        break;
    case PAGE_STATUS: {
        uint8_t state = p[1] & 3;                /* 1 shutdown requested, 3 forced; 2 aborted */
        s.down = state == 1 || state == 3;
        s.down_ms = now;
        if (s.down || !(p[7] & 1)) s.valid = false;   /* bit 0 of the last byte at 0: "clear the list" */
        break;
    }
    default:
        break;                                   /* maker, product, battery: nothing about cars */
    }
    taskEXIT_CRITICAL(&s_mux);
}

void ov_radar_reset(void)
{
    taskENTER_CRITICAL(&s_mux);
    memset(&s, 0, sizeof s);
    taskEXIT_CRITICAL(&s_mux);
}

/* four cars of a page: 2 bits of threat and 2 of side each, 6 of distance, 4 of speed, the lowest bits first */
static void add(ov_radar_t *r, const uint8_t p[8])
{
    uint32_t range = (uint32_t)p[3] | (uint32_t)p[4] << 8 | (uint32_t)p[5] << 16;
    for (int i = 0; i < 4; i++) {
        int threat = p[1] >> 2 * i & 3;
        if (!threat) continue;                   /* the other fields mean nothing; 3 is reserved, but it is a car */
        ov_radar_car_t c = {
            .fast = threat == 2,
            .range_m = (float)(range >> 6 * i & 0x3F) * 3.125f,
            .closing_ms = (float)(p[6 + i / 2] >> 4 * (i & 1) & 0x0F) * 3.04f,
        };
        int at = r->n++;                         /* the profile gives no order */
        for (; at > 0 && r->car[at - 1].range_m > c.range_m; at--) r->car[at] = r->car[at - 1];
        r->car[at] = c;
    }
}

ov_radar_state_t ov_radar_get(ov_radar_t *out, uint32_t now)
{
    memset(out, 0, sizeof *out);
    taskENTER_CRITICAL(&s_mux);
    if ((s.valid || s.error) && (int32_t)(now - s.target_ms) >= OV_RADAR_STALE_MS) s.valid = s.error = false;
    ov_radar_state_t st = !s.seen ? OV_RADAR_NEVER : s.error ? OV_RADAR_ERROR : s.valid ? OV_RADAR_OK : OV_RADAR_LOST;
    if (st == OV_RADAR_OK) {
        add(out, s.a);
        if ((int32_t)(now - s.b_ms) < STALE_B_MS) add(out, s.b);
    }
    taskEXIT_CRITICAL(&s_mux);
    return st;
}

int ov_radar_alert(ov_radar_alert_t *a, ov_radar_state_t st, const ov_radar_t *r, uint32_t now)
{
    if (st != OV_RADAR_OK) { a->level = 0; return 0; }
    int level = 0;
    for (int i = 0; i < r->n; i++) if (level < 1 + r->car[i].fast) level = 1 + r->car[i].fast;
    if (level >= 1) a->any_ms = now;
    if (level == 2) a->fast_ms = now;
    if (level > a->level) { a->level = (uint8_t)level; return level; }
    if (a->level == 2 && now - a->fast_ms >= REARM_MS) a->level = 1;
    if (a->level == 1 && now - a->any_ms >= REARM_MS) a->level = 0;
    return 0;
}
