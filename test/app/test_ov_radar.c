/* Host test of app/main/ov_radar.c. The first page was sent by a real radar and published on the Garmin developer forum
 * (Connect IQ, discussion 4068); the others are made up from the ANT+ profile. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ov_radar.h"

static ov_radar_t r;
static void page(uint32_t t, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f, uint8_t g, uint8_t h) { ov_radar_page((uint8_t[8]){ a, b, c, d, e, f, g, h }, t); }
static bool car(int i, float m, float ms, bool fast) { return fabsf(r.car[i].range_m - m) < 0.01f && fabsf(r.car[i].closing_ms - ms) < 0.01f && r.car[i].fast == fast; }

int main(void)
{
    uint32_t t = 5000;
    assert(ov_radar_get(&r, t) == OV_RADAR_NEVER && r.n == 0);
    page(t, 0x52, 0xFF, 0xFF, 0, 0, 0, 0, 0);                  /* battery: connected, but nothing about cars yet */
    assert(ov_radar_get(&r, t) == OV_RADAR_NEVER);

    page(t, 48, 21, 0, 195, 130, 137, 64, 4);
    assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 3);
    assert(car(0, 9.375f, 0, false) && car(1, 34.375f, 12.16f, false) && car(2, 75, 12.16f, false));

    /* each place alone, with the largest values; a place with threat 0 is not read */
    for (int i = 0; i < 4; i++) {
        uint32_t m = 63u << 6 * i;
        page(t, 0x30, (uint8_t)(2 << 2 * i), 0, (uint8_t)m, (uint8_t)(m >> 8), (uint8_t)(m >> 16), i < 2 ? 15 << 4 * i : 0, i > 1 ? 15 << 4 * (i - 2) : 0);
        assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 1 && car(0, 196.875f, 45.6f, true));
    }
    page(t, 0x30, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);
    assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 0);
    page(t, 0x30, 3, 0, 10, 0, 0, 1, 0);                       /* reserved threat: still a car */
    assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 1 && !r.car[0].fast);

    /* eight cars on two pages, the nearest first whatever the order; the second page ends alone */
    page(t, 0x30, 0x55, 0, 40 | (uint8_t)(30 << 6), 30 >> 2 | (uint8_t)(20 << 4), 20 >> 4 | 10 << 2, 0, 0);
    page(t, 0x31, 0x95, 0, 35 | (uint8_t)(25 << 6), 25 >> 2 | (uint8_t)(15 << 4), 15 >> 4 | 5 << 2, 0, 0);
    assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 8);
    for (int i = 0; i < 8; i++) assert(car(i, (float)(5 + 5 * i) * 3.125f, 0, i == 0));
    page(t + 900, 0x30, 0x01, 0, 40, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 999) == OV_RADAR_OK && r.n == 5);
    assert(ov_radar_get(&r, t + 1000) == OV_RADAR_OK && r.n == 1);

    /* silence: nothing is known after two seconds, battery pages or not; the old cars do not come back */
    t += 900;
    page(t + 1900, 0x52, 0, 0, 0, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 1999) == OV_RADAR_OK && r.n == 1);
    assert(ov_radar_get(&r, t + 2000) == OV_RADAR_LOST && r.n == 0);
    t += 3000;
    page(t, 0x31, 0x01, 0, 7, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t) == OV_RADAR_OK && r.n == 1 && car(0, 21.875f, 0, false));

    /* error: at once, and until cars or an empty list come again */
    page(t, 0x57, 0xFF, 0x4F, 0, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t) == OV_RADAR_ERROR && r.n == 0);
    assert(ov_radar_get(&r, t + 2000) == OV_RADAR_LOST);
    page(t + 2100, 0x57, 0xFF, 0x4F, 0, 0, 0, 0, 0);
    page(t + 2200, 0x30, 0, 0, 0, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 2200) == OV_RADAR_OK);

    /* switching off: the target pages in between are not shown; "aborted" brings them back, and so do 2 s without that page */
    t += 2200;
    page(t, 0x01, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);
    page(t + 100, 0x30, 1, 0, 9, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 100) == OV_RADAR_LOST && r.n == 0);
    page(t + 200, 0x01, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);
    page(t + 300, 0x30, 1, 0, 9, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 300) == OV_RADAR_OK && r.n == 1);
    page(t + 400, 0x01, 0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);   /* forced, from an older radar */
    page(t + 2399, 0x30, 1, 0, 9, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 2399) == OV_RADAR_LOST);
    page(t + 2400, 0x30, 1, 0, 9, 0, 0, 0, 0);
    assert(ov_radar_get(&r, t + 2400) == OV_RADAR_OK && r.n == 1);
    page(t + 2500, 0x01, 0xFC, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);  /* works normally: no action */
    assert(ov_radar_get(&r, t + 2500) == OV_RADAR_OK && r.n == 1);
    page(t + 2600, 0x01, 0xFC, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE);  /* "clear the list" */
    assert(ov_radar_get(&r, t + 2600) == OV_RADAR_LOST && r.n == 0);

    /* the clock of the device starts again from 0 after 49 days */
    ov_radar_reset();
    assert(ov_radar_get(&r, 0) == OV_RADAR_NEVER);
    page(UINT32_MAX - 500, 0x30, 1, 0, 9, 0, 0, 0, 0);
    assert(ov_radar_get(&r, 1000) == OV_RADAR_OK && ov_radar_get(&r, 1600) == OV_RADAR_LOST);

    /* tones: the first car, then a fast one; not again for the same or one more, nor for a car missing for a moment */
    ov_radar_alert_t a = { 0 };
    ov_radar_t none = { 0 }, slow = { .n = 1 }, two = { .n = 2 }, fast = { .n = 2, .car = { [1] = { .fast = true } } };
#define TONE(what, at) ov_radar_alert(&a, OV_RADAR_OK, &what, at)
    assert(TONE(none, 0) == 0 && TONE(slow, 200) == 1 && TONE(slow, 400) == 0 && TONE(two, 600) == 0);
    assert(TONE(none, 800) == 0 && TONE(slow, 2000) == 0);
    assert(TONE(fast, 2200) == 2 && TONE(fast, 2400) == 0 && TONE(slow, 2600) == 0 && TONE(fast, 3000) == 0);
    assert(TONE(slow, 5000) == 0 && TONE(fast, 5200) == 2);    /* another fast one, 2 s after the first is gone */
    assert(TONE(none, 7200) == 0 && TONE(none, 7400) == 0 && TONE(slow, 7600) == 1);
    assert(ov_radar_alert(&a, OV_RADAR_LOST, &none, 7800) == 0 && TONE(slow, 8000) == 1);   /* back after no data */
    puts("ok ov_radar");
    return 0;
}
