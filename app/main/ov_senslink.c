/* openvelo: see ov_senslink.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include "ov_senslink.h"
#include "config.h"
#include "ov_profile.h"
#include "ov_store.h"

typedef struct { uint16_t num; uint8_t type, pad; char id[12]; } link_t;
typedef struct {
    uint8_t version, wait_s, count, pad;
    link_t link[CFG_MAX_SENSORS];
} blob_t;

#define VERSION 1
_Static_assert(sizeof((link_t *)0)->id == sizeof((ov_profile_t *)0)->id, "an activity id fits");

static blob_t s_b = { .version = VERSION, .wait_s = OV_SENSLINK_WAIT_DEF };
static bool s_loaded;

static void load(void)
{
    if (s_loaded || !ov_store_ready()) return;   /* card not there yet: ask again later */
    s_loaded = true;
    blob_t t;
    if (ov_store_load("senslink", &t, sizeof t) != sizeof t || t.version != VERSION || t.count > CFG_MAX_SENSORS) return;
    if (t.wait_s > OV_SENSLINK_WAIT_MAX) t.wait_s = OV_SENSLINK_WAIT_DEF;
    for (int i = 0; i < t.count; i++) t.link[i].id[sizeof t.link[i].id - 1] = 0;
    s_b = t;
}

static int find(uint8_t type, uint16_t num)
{
    load();
    for (int i = 0; i < s_b.count; i++)
        if (s_b.link[i].type == type && s_b.link[i].num == num) return i;
    return -1;
}

static void drop(int i)
{
    memmove(&s_b.link[i], &s_b.link[i + 1], (size_t)(s_b.count - i - 1) * sizeof s_b.link[0]);
    memset(&s_b.link[--s_b.count], 0, sizeof s_b.link[0]);
}

/* the list has room for every paired sensor, so a full one holds links of sensors that are gone */
static void drop_unpaired(void)
{
    const app_cfg_t *c = config_get();
    for (int i = s_b.count - 1; i >= 0; i--) {
        bool paired = false;
        for (int k = 0; k < c->nsensors && k < CFG_MAX_SENSORS; k++)
            paired |= c->sensors[k].dev_type == s_b.link[i].type && c->sensors[k].dev_num == s_b.link[i].num;
        if (!paired) drop(i);
    }
}

const char *ov_senslink_get(uint8_t type, uint16_t num)
{
    int i = find(type, num);
    return i < 0 ? "" : s_b.link[i].id;
}

bool ov_senslink_set(uint8_t type, uint16_t num, const char *id)
{
    int i = find(type, num);
    if (!id || !id[0]) {
        if (i < 0) return true;
        drop(i);
    } else {
        if (i < 0) {
            if (s_b.count == CFG_MAX_SENSORS) drop_unpaired();
            if (s_b.count == CFG_MAX_SENSORS) return false;
            i = s_b.count++;
            s_b.link[i].type = type;
            s_b.link[i].num = num;
        }
        snprintf(s_b.link[i].id, sizeof s_b.link[i].id, "%s", id);
    }
    return ov_store_save("senslink", &s_b, sizeof s_b);
}

int ov_senslink_act(uint8_t type, uint16_t num)
{
    const char *id = ov_senslink_get(type, num);
    for (int i = 0; id[0] && i < ov_profile_count(); i++)
        if (!strcmp(ov_profile(i)->id, id)) return ov_profile(i)->hidden ? -1 : i;
    return -1;
}

int ov_senslink_wait(void) { load(); return s_b.wait_s; }

void ov_senslink_set_wait(int s)
{
    load();
    s_b.wait_s = (uint8_t)(s < 0 ? 0 : s > OV_SENSLINK_WAIT_MAX ? OV_SENSLINK_WAIT_MAX : s);
    ov_store_save("senslink", &s_b, sizeof s_b);
}
