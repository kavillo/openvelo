/* Host test of app/main/trip.c: laps when the length of the automatic lap changes during a ride.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "ant.h"
#include "config.h"
#include "stats.h"
#include "trip.h"

static int64_t s_us = 1000000;
int64_t esp_timer_get_time(void) { return s_us; }
static app_cfg_t s_cfg;
app_cfg_t *config_get(void) { return &s_cfg; }
float ant_wheel_m(void) { return 2.0f; }
bool stats_paused(void) { return false; }
uint32_t stats_session_ms(void) { return (uint32_t)(s_us / 1000); }

static uint32_t s_revs;
static void go(int m)   /* 10 m a second */
{
    for (int i = 0; i < m / 10; i++) { s_us += 1000000; s_revs += 5; trip_wheel(s_revs, true); }
}
static void start(int lap_m)
{
    s_cfg.lap_len_m = (uint16_t)lap_m;
    trip_reset();
    trip_wheel(s_revs, true);
}

int main(void)
{
    start(1000); go(2500);
    assert(trip_laps() == 2 && (int)trip_lap_distance_m() == 500);          /* as always */

    start(0); go(50000); assert(trip_laps() == 0);
    s_cfg.lap_len_m = 1000; go(10);                                         /* switched on at km 50: one lap, not fifty */
    assert(trip_laps() == 1 && (int)trip_prev_lap_distance_m() == 50010 && trip_prev_lap_time_ms() > 4000000);
    go(1000); assert(trip_laps() == 2 && (int)trip_prev_lap_distance_m() == 1000 && !trip_prev_lap_manual());

    start(5000); go(4200); s_cfg.lap_len_m = 1000; go(10);                  /* shorter */
    assert(trip_laps() == 1 && (int)trip_prev_lap_distance_m() == 4210);
    start(1000); go(400); s_cfg.lap_len_m = 5000; go(4000);                 /* longer: the lap goes on */
    assert(trip_laps() == 0); go(600); assert(trip_laps() == 1 && (int)trip_prev_lap_distance_m() == 5000);
    start(1000); go(400); s_cfg.lap_len_m = 0; go(5000); assert(trip_laps() == 0);   /* off */
    puts("PASS: laps when their length changes in a ride");
    return 0;
}
