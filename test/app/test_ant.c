/* Host test of app/main/ant.c: several sensors of a kind on one channel, with the frames of the nRF made up from what
 * ant.c documents (not recorded on a unit). SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "ant.h"
#include "nrf_link.h"
#include "ov_radar.h"
#include "shifting.h"

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)1; }
int xSemaphoreTake(SemaphoreHandle_t s, unsigned wait) { return 1; }
int xSemaphoreGive(SemaphoreHandle_t s) { return 1; }
static int64_t s_ms = 1000;
int64_t esp_timer_get_time(void) { return s_ms * 1000; }
static uint8_t s_tx[8];
static int s_sent;
esp_err_t nrf_link_send(uint8_t type, uint8_t cmd, const void *p, uint8_t n)
{
    if (cmd != 0x01) return ESP_OK;
    assert(n == 8);
    memcpy(s_tx, p, 8);
    s_sent++;
    return ESP_OK;
}
void ov_calib_page(const uint8_t *p) {}
void ov_calib_request(uint8_t p[8]) {}

static void frame(uint8_t cmd, const uint8_t p[8])
{
    uint8_t f[16] = { 0 };
    f[5] = cmd;
    memcpy(f + 6, p, 8);
    assert(ant_handle_frame(f, sizeof f));
}
static void event(uint8_t type, uint16_t num, uint8_t status) { frame(0x01, (uint8_t[8]){ 0x17, type, num & 0xFF, 0, 5, status, 0, 0 }); }
static void page(uint8_t type) { frame(type, (uint8_t[8]){ 1, 0, 0, 0, 0, 0, 0, 0 }); }
static void gear(int f, int ftot, int r, int rtot) { frame(ANT_DEV_SHIFTING, (uint8_t[8]){ 1, 0, 0, (f - 1) << 5 | (r - 1), ftot << 5 | rtot, 0, 0, 0 }); }
static void battery(int volt) { frame(ANT_DEV_SHIFTING, (uint8_t[8]){ 0x52, 0, 0x01, 0, 0, 0, 0, 2 << 4 | volt }); }
static bool shows(int f, int r, int rtot)   /* what the gear fields and the ride file read (shifting.c, the real one) */
{
    shifting_t g;
    shifting_get(&g);
    return shifting_live() && g.front_valid == (f > 0) && (!f || g.front == f) && g.rear == r && g.rear_total == rtot;
}
static void wheel(uint16_t t, uint16_t revs) { frame(ANT_DEV_SPEED, (uint8_t[8]){ 0, 0, 0, 0, t & 0xFF, t >> 8, revs & 0xFF, revs >> 8 }); }
static const ant_channel_t *ch(uint8_t type)
{
    size_t n;
    const ant_channel_t *c = ant_channels(&n);
    for (size_t i = 0; i < n; i++) if (c[i].dev_type == type) return &c[i];
    return NULL;
}
static bool sh_live(void) { return ant_live(ANT_DEV_SHIFTING, ANT_DEV_SHIFTING); }

int main(void)
{
    ant_init(NULL, NULL);
    /* one of its kind, as before: 25 s, searched for again when the time is up, pages count at once */
    ant_connect(ANT_DEV_HR, 500, 1);
    assert(s_tx[0] == 0x17 && s_tx[1] == ANT_DEV_HR && s_tx[2] == (500 & 0xFF) && s_tx[3] == 500 >> 8 && s_tx[6] == 25);
    int sent = s_sent;
    event(ANT_DEV_HR, 500, 5);
    assert(s_sent == sent + 1 && ch(ANT_DEV_HR)->state == ANT_ST_SEARCHING);
    page(ANT_DEV_HR);
    assert(ant_live(ANT_DEV_HR, ANT_DEV_HR));

    /* a radar: its pages reach ov_radar.c; another radar, or none, starts from nothing */
    ov_radar_t cars;
    ant_connect(ANT_DEV_RADAR, 440, 5);
    frame(ANT_DEV_RADAR, (uint8_t[8]){ 0x30, 0x02, 0, 10, 0, 0, 5, 0 });
    assert(ant_live(ANT_DEV_RADAR, ANT_DEV_RADAR) && ov_radar_get(&cars, (uint32_t)s_ms) == OV_RADAR_OK && cars.n == 1 && cars.car[0].fast);
    ant_connect(ANT_DEV_RADAR, 441, 5);
    assert(ov_radar_get(&cars, (uint32_t)s_ms) == OV_RADAR_NEVER && !cars.n);
    frame(ANT_DEV_RADAR, (uint8_t[8]){ 0x30, 0, 0, 0, 0, 0, 0, 0 });
    assert(ov_radar_get(&cars, (uint32_t)s_ms) == OV_RADAR_OK && !cars.n);
    ant_forget(ANT_DEV_RADAR);
    assert(ov_radar_get(&cars, (uint32_t)s_ms) == OV_RADAR_NEVER);

    /* one of two: its own time, and no second search when it is up */
    ant_connect_one_of(ANT_DEV_SHIFTING, 0x1265, 5, 7);
    assert(s_tx[2] == 0x65 && s_tx[3] == 0x12 && s_tx[4] == 5 && s_tx[6] == 7);
    sent = s_sent;
    event(ANT_DEV_SHIFTING, 0x1265, 5);
    assert(s_sent == sent && ch(ANT_DEV_SHIFTING)->state == ANT_ST_TIMEOUT);

    /* connected, then the other one takes the channel */
    ant_connect_one_of(ANT_DEV_SHIFTING, 0x1265, 5, 7);
    event(ANT_DEV_SHIFTING, 0x1265, 3);
    gear(2, 2, 5, 12);
    battery(3);
    assert(sh_live() && shows(2, 5, 12));
    s_ms += 5000;
    ant_connect_one_of(ANT_DEV_SHIFTING, 0x34CA, 5, 7);
    shifting_t g;
    shifting_get(&g);
    assert(!sh_live() && !shifting_live() && !g.batt_valid && !g.rear_total);   /* "--", not the gear of the other bike */
    gear(2, 2, 6, 12);                           /* still the first one's */
    event(ANT_DEV_SHIFTING, 0x1265, 3);
    event(ANT_DEV_SHIFTING, 0x1265, 5);
    gear(2, 2, 7, 12);
    assert(!sh_live() && !shifting_live() && ch(ANT_DEV_SHIFTING)->state == ANT_ST_SEARCHING);
    s_ms += 1000;
    event(ANT_DEV_SHIFTING, 0x34CA, 3);
    gear(1, 0, 9, 13);                           /* the other bike: one chainring, 13 speeds */
    shift_change_t c;
    assert(shows(0, 9, 13) && shifting_next_change(&c) && c.rear == 9 && !shifting_next_change(&c));
    shifting_get(&g);
    assert(g.shifts == 0);                       /* another bike is not a shift */
    gear(1, 0, 10, 13);
    shifting_get(&g);
    assert(g.shifts == 1 && shows(0, 10, 13));
    assert(sh_live() && ch(ANT_DEV_SHIFTING)->since_ms == s_ms);
    s_ms += 5000;
    event(ANT_DEV_SHIFTING, 0x34CA, 3);          /* the report every 5 s does not start the time again */
    assert(ch(ANT_DEV_SHIFTING)->since_ms == s_ms - 5000);
    ant_connect_one_of(ANT_DEV_SHIFTING, 0x34CA, 5, 7);   /* the same one again: its gears stay */
    shifting_get(&g);
    assert(g.rear == 10 && g.rear_total == 13);

    /* wheels of two bikes: the counter of the second one is not distance */
    ant_connect_one_of(ANT_DEV_SPEED, 11, 1, 10);
    event(ANT_DEV_SPEED, 11, 3);
    wheel(1000, 100);
    wheel(2000, 102);
    ant_sensors_t v;
    ant_get(&v);
    assert(v.wheel_revs == 2);
    ant_connect_one_of(ANT_DEV_SPEED, 22, 1, 10);
    event(ANT_DEV_SPEED, 22, 3);
    wheel(500, 40000);
    wheel(1500, 40003);
    ant_get(&v);
    assert(v.wheel_revs == 5);

    ant_forget(ANT_DEV_SHIFTING);
    assert(!ch(ANT_DEV_SHIFTING) && ch(ANT_DEV_SPEED)->dev_num == 22);
    ant_connect(ANT_DEV_SHIFTING, 0x1265, 5);    /* alone again: pages count at once */
    page(ANT_DEV_SHIFTING);
    assert(sh_live());
    puts("PASS: sensors of a kind on one channel");
    return 0;
}
