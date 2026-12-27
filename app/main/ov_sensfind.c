/* openvelo: see ov_sensfind.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "ov_sensfind.h"

#define LIVE_MIN_MS  2000    /* a sensor stays connected at least this long before another one has its turn */
#define STALE_MS     15000   /* longer than any search: the nRF did not say that it gave up */
#define SLOT_MIN_S   5
#define SLOT_MAX_S   10

typedef struct { uint8_t type; uint16_t num; bool tried, seen; } mark_t;
static mark_t s_m[OV_FIND_MAX * 2];   /* sensors may be removed and added while the unit is on */
static int s_nm;
static bool s_open, s_back;           /* s_back: a sensor that made room gets its channel back */
static uint32_t s_end;

static mark_t *mark(uint8_t type, uint16_t num, bool add)
{
    for (int i = 0; i < s_nm; i++) if (s_m[i].type == type && s_m[i].num == num) return &s_m[i];
    if (!add || s_nm == (int)(sizeof s_m / sizeof *s_m)) return NULL;
    s_m[s_nm] = (mark_t){ .type = type, .num = num };
    return &s_m[s_nm++];
}

static bool tried(const ov_find_sensor_t *s) { const mark_t *m = mark(s->type, s->num, false); return m && m->tried; }

void ov_find_open(uint32_t now_ms, uint32_t end_ms)
{
    (void)now_ms;
    s_open = s_back = true;
    s_end = end_ms;
}
void ov_find_close(void) { s_open = false; }
void ov_find_tried(uint8_t type, uint16_t num) { mark_t *m = mark(type, num, true); if (m) m->tried = true; }
void ov_find_saw(uint8_t type, uint16_t num) { mark_t *m = mark(type, num, true); if (m) m->seen = true; }
bool ov_find_seen(uint8_t type, uint16_t num) { const mark_t *m = mark(type, num, false); return m && m->seen; }

int ov_find_next(const ov_find_sensor_t *s, int n, uint8_t type, const ov_find_ch_t *ch, bool hold)
{
    int cur = -1, first = -1, others = 0;
    for (int i = 0; i < n; i++) {
        if (s[i].type != type) continue;
        if (first < 0) first = i;
        if (s[i].num == ch->num) cur = i;
        else others++;
    }
    if (cur < 0) return first;                      /* the channel is for a sensor that was removed */
    if (!others) return ch->failed ? cur : -1;
    if (ch->live) {
        if (!s_open || hold || ch->for_ms < LIVE_MIN_MS) return -1;
        for (int i = 0; i < n; i++)
            if (s[i].type == type && i != cur && s[i].act >= 0 && s[i].act != s[cur].act && !tried(&s[i])) return i;
        return -1;
    }
    if (!ch->failed && ch->for_ms < STALE_MS) return -1;
    if (hold && ch->heard) return cur;
    for (int i = 0; s_open && i < n; i++)
        if (s[i].type == type && i != cur && !tried(&s[i])) return i;
    if (s_back && !ov_find_seen(type, ch->num)) {
        for (int i = 0; i < n; i++) {
            if (s[i].type != type || i == cur || !ov_find_seen(type, s[i].num)) continue;
            if (!s_open) s_back = false;            /* once: from here on they take turns */
            return i;
        }
    }
    for (int k = 1; k < n; k++)
        if (s[(cur + k) % n].type == type) return (cur + k) % n;
    return -1;
}

int ov_find_slot_s(const ov_find_sensor_t *s, int n, uint8_t type, uint32_t now_ms)
{
    int left = 0;
    for (int i = 0; i < n; i++) left += s[i].type == type && !tried(&s[i]);
    if (!s_open || !left || (int32_t)(s_end - now_ms) <= 0) return SLOT_MAX_S;
    int t = (int)((s_end - now_ms) / 1000) / left;
    return t < SLOT_MIN_S ? SLOT_MIN_S : t > SLOT_MAX_S ? SLOT_MAX_S : t;
}

bool ov_find_over(const ov_find_sensor_t *s, int n, uint32_t now_ms)
{
    if ((int32_t)(now_ms - s_end) >= 0) return true;
    int linked = 0;
    for (int i = 0; i < n; i++) {
        if (s[i].act < 0) continue;
        linked++;
        if (!ov_find_seen(s[i].type, s[i].num)) return false;
    }
    return linked > 0;
}

int ov_find_acts(const ov_find_sensor_t *s, int n, uint8_t acts[OV_FIND_MAX])
{
    uint32_t set = 0;
    for (int i = 0; i < n; i++)
        if (s[i].act >= 0 && s[i].act < 32 && ov_find_seen(s[i].type, s[i].num)) set |= 1u << s[i].act;
    int k = 0;
    for (int a = 0; a < 32 && k < OV_FIND_MAX; a++) if (set >> a & 1) acts[k++] = (uint8_t)a;
    return k;
}
