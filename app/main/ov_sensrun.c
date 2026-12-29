/* openvelo: see ov_sensrun.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "ant.h"
#include "config.h"
#include "ov_profile.h"
#include "ov_senslink.h"
#include "ov_sensrun.h"
#include "ride.h"
#include "ui.h"
#include "ui_port.h"

_Static_assert(OV_FIND_MAX == CFG_MAX_SENSORS && OV_PROFILES_MAX <= OV_FIND_MAX, "every paired sensor and activity fits");

#define SEARCH_MIN_MS 10000             /* the wait leaves at least this much for the search */
#define KEEP_MS       (5 * 60 * 1000)   /* an offer not shown by then (the rider is in the menus) is dropped */

typedef enum { NOT_STARTED, STARTED, WAITING, OFFER, DONE } step_t;
static step_t s_step;
static uint32_t s_from;                 /* when the unit was turned on, or left "In carica" */
static uint32_t s_offer_ms;
static char s_act_id[12];               /* the activity in use when the wait began */
static uint8_t s_acts[OV_FIND_MAX];
static int s_nacts;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static int sensors(ov_find_sensor_t *s)
{
    const app_cfg_t *c = config_get();
    int n = c->nsensors < CFG_MAX_SENSORS ? c->nsensors : CFG_MAX_SENSORS;
    for (int i = 0; i < n; i++) {
        s[i].type = c->sensors[i].dev_type;
        s[i].num = c->sensors[i].dev_num;
        s[i].act = ov_senslink_act(s[i].type, s[i].num);
    }
    return n;
}

static int same_kind(const ov_find_sensor_t *s, int n, uint8_t type)
{
    int k = 0;
    for (int i = 0; i < n; i++) k += s[i].type == type;
    return k;
}

static const ant_channel_t *channel(uint8_t type)
{
    size_t n;
    const ant_channel_t *ch = ant_channels(&n);
    for (size_t i = 0; i < n; i++) if (ch[i].dev_type == type) return &ch[i];
    return NULL;
}

static void open_channel(const ov_find_sensor_t *s, int n, int i)
{
    const cfg_sensor_t *e = &config_get()->sensors[i];
    if (same_kind(s, n, e->dev_type) < 2) {
        ant_connect(e->dev_type, e->dev_num, e->trans_type);
    } else {
        int slot = ov_find_slot_s(s, n, e->dev_type, now_ms());
        ov_find_tried(e->dev_type, e->dev_num);
        ant_connect_one_of(e->dev_type, e->dev_num, e->trans_type, (uint8_t)slot);
    }
}

/* of several sensors of a kind: the one of the activity in use, else one with an activity, else the first */
static int first_of(const ov_find_sensor_t *s, int n, uint8_t type)
{
    int best = -1, score = -1, cur = ov_profile_current();
    for (int i = 0; i < n; i++) {
        if (s[i].type != type) continue;
        int k = s[i].act < 0 ? 0 : s[i].act == cur ? 2 : 1;
        if (k > score) { best = i; score = k; }
    }
    return best;
}

static void wait_begin(void)
{
    int wait = ov_senslink_wait();
    s_step = wait ? WAITING : DONE;
    if (!wait) return;
    uint32_t now = now_ms(), end = s_from + (uint32_t)wait * 1000;
    if ((int32_t)(end - now) < SEARCH_MIN_MS) end = now + SEARCH_MIN_MS;
    const ov_profile_t *p = ov_profile(ov_profile_current());
    memcpy(s_act_id, p->id, sizeof s_act_id);
    ov_find_open(now, end);
}

void ov_sensrun_start(void)
{
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    ui_lock();
    s_step = STARTED;
    if (!ui_charge_screen_active()) wait_begin();
    int n = sensors(s);
    ui_unlock();
    for (int i = 0; i < n; i++) {
        bool again = false;
        for (int k = 0; k < i; k++) again |= s[k].type == s[i].type;
        if (again) continue;                /* its turn comes in the tick */
        ui_lock();
        n = sensors(s);                     /* the rider may be at the list */
        if (i >= n) { ui_unlock(); break; }
        uint8_t type = s[i].type;
        bool sent = true;
        int pick = first_of(s, n, type);
        if (ant_nrf_live(type)) {           /* kept open by the nRF across a restart of the ESP32 */
            const ant_channel_t *ch = channel(type);
            int open = -1;                  /* it reports only the low byte of the number */
            for (int k = 0; ch && k < n; k++)
                if (s[k].type == type && (s[k].num & 0xFF) == (ch->dev_num & 0xFF)) open = k;
            if (same_kind(s, n, type) < 2) open = pick;
            if (open >= 0) {
                const cfg_sensor_t *e = &config_get()->sensors[open];
                ant_track(type, e->dev_num, e->trans_type);
                ov_find_tried(type, e->dev_num);
                sent = false;
            }
        }
        if (sent) open_channel(s, n, pick);
        ui_unlock();
        if (sent) vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static void channels_tick(const ov_find_sensor_t *s, int n, uint32_t now)
{
    for (int i = 0; i < n; i++) {
        uint8_t type = s[i].type;
        bool again = false;
        for (int k = 0; k < i; k++) again |= s[k].type == type;
        const ant_channel_t *c = channel(type);
        if (again || !c) continue;
        bool live = ant_live(type, type), several = same_kind(s, n, type) > 1;
        if (!several && !c->one_of) {       /* ant.c looks for it until it answers */
            if (live) ov_find_saw(type, s[i].num);
            continue;
        }
        ov_find_ch_t ch = { .num = c->dev_num, .live = live, .failed = c->state == ANT_ST_TIMEOUT,
                            .heard = c->pages > 0, .for_ms = now - c->since_ms };
        if (live) ov_find_saw(type, ch.num);
        int next = ov_find_next(s, n, type, &ch, ride_mode() != RIDE_IDLE);
        if (next >= 0) open_channel(s, n, next);
    }
}

static bool act_changed(void)
{
    const ov_profile_t *p = ov_profile(ov_profile_current());
    return !p || strncmp(p->id, s_act_id, sizeof s_act_id) != 0;
}

void ov_sensrun_tick(void)
{
    if (s_step == NOT_STARTED) {
        if (ui_charge_screen_active()) s_from = now_ms();
        return;
    }
    ui_lock();
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = sensors(s);
    uint32_t now = now_ms();
    if (s_step == STARTED) {                /* started by the cable: turned on when "In carica" goes */
        if (ui_charge_screen_active()) s_from = now;
        else wait_begin();
    }
    channels_tick(s, n, now);
    /* a ride or a choice made by the rider meanwhile: nothing to ask any more */
    if ((s_step == WAITING || s_step == OFFER) && (ride_mode() != RIDE_IDLE || act_changed())) {
        s_step = DONE;
        ov_find_close();
    }
    if (s_step == WAITING && ov_find_over(s, n, now)) {
        ov_find_close();
        s_nacts = ov_find_acts(s, n, s_acts);
        bool ask = s_nacts > 1 || (s_nacts == 1 && s_acts[0] != ov_profile_current());
        s_step = ask ? OFFER : DONE;
        s_offer_ms = now;
    }
    if (s_step == OFFER && now - s_offer_ms > KEEP_MS) s_step = DONE;
    ui_unlock();
}

void ov_sensrun_pair(uint8_t type, uint16_t num, uint8_t trans)
{
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = sensors(s);
    for (int i = 0; i < n; i++)
        if (s[i].type == type && s[i].num == num) { open_channel(s, n, i); return; }
    ant_connect(type, num, trans);
}

void ov_sensrun_forget(int idx)
{
    if (idx < 0 || idx >= config_get()->nsensors) return;
    cfg_sensor_t e = config_get()->sensors[idx];
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = sensors(s);
    /* with another one of its kind the channel stays: the next tick gives it to that one */
    if (same_kind(s, n, e.dev_type) < 2) ant_forget(e.dev_type);
    ov_senslink_set(e.dev_type, e.dev_num, "");
    config_sensor_remove(idx);
}

int ov_sensrun_take(uint8_t acts[OV_FIND_MAX])
{
    if (s_step != OFFER) return 0;
    s_step = DONE;
    /* the list of activities may have changed since */
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = ov_find_acts(s, sensors(s), acts);
    return n == 1 && acts[0] == ov_profile_current() ? 0 : n;
}

int ov_sensrun_now(uint8_t acts[OV_FIND_MAX], bool *own)
{
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = sensors(s), k = 0;
    uint32_t set = 0;
    for (int i = 0; i < n; i++) {
        const ant_channel_t *c = channel(s[i].type);
        if (s[i].act < 0 || !c || !ant_live(s[i].type, s[i].type)) continue;
        if (same_kind(s, n, s[i].type) > 1 && c->dev_num != s[i].num) continue;   /* the other bike's has the channel */
        set |= 1u << s[i].act;
    }
    *own = set >> ov_profile_current() & 1;
    for (int a = 0; a < OV_PROFILES_MAX && !*own; a++) if (set >> a & 1) acts[k++] = (uint8_t)a;
    return k;
}

void ov_sensrun_asked(void)
{
    if (s_step != WAITING && s_step != OFFER) return;
    s_step = DONE;
    ov_find_close();
}

void ov_sensrun_chose(int act)
{
    ov_find_sensor_t s[CFG_MAX_SENSORS];
    int n = sensors(s);
    for (int i = 0; i < n; i++) {
        const ant_channel_t *c = channel(s[i].type);
        if (s[i].act != act || !c || c->dev_num == s[i].num || !ov_find_seen(s[i].type, s[i].num)) continue;
        if (same_kind(s, n, s[i].type) > 1) open_channel(s, n, i);
    }
}
