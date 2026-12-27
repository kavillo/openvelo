/* Host test of app/main/ov_senslink.c: which activity a sensor belongs to. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "ov_profile.h"
#include "ov_senslink.h"
#include "ov_store.h"

static bool s_ready, s_fail;
static unsigned char s_saved[512];
static size_t s_len;
bool ov_store_ready(void) { return s_ready; }
size_t ov_store_load(const char *name, void *data, size_t size)
{
    assert(!strcmp(name, "senslink"));
    if (!s_len || s_len > size) return 0;
    memcpy(data, s_saved, s_len);
    return s_len;
}
bool ov_store_save(const char *name, const void *data, size_t len)
{
    if (s_fail || !s_ready) return false;
    assert(!strcmp(name, "senslink") && len <= sizeof s_saved);
    memcpy(s_saved, data, len);
    s_len = len;
    return true;
}
static app_cfg_t s_cfg;
app_cfg_t *config_get(void) { return &s_cfg; }
static ov_profile_t s_p[3] = { { .id = "road" }, { .id = "gravel" }, { .id = "a1" } };
static int s_np = 3;
int ov_profile_count(void) { return s_np; }
const ov_profile_t *ov_profile(int i) { return i >= 0 && i < s_np ? &s_p[i] : NULL; }

int main(int argc, char **argv)
{
    if (argc > 1) {   /* a new start with what the first one saved, or with something else */
        FILE *f = fopen(argv[1], "rb");
        assert(f);
        s_len = fread(s_saved, 1, sizeof s_saved, f);
        fclose(f);
        s_ready = true;
        bool bad = argc > 2;
        if (bad) s_saved[0] ^= 0xFF;                           /* another version */
        assert(ov_senslink_wait() == (bad ? OV_SENSLINK_WAIT_DEF : 60));
        assert(!strcmp(ov_senslink_get(34, 101), bad ? "" : "gravel"));
        return 0;
    }
    assert(ov_senslink_wait() == 30 && ov_senslink_act(34, 101) == -1);   /* no card yet */
    s_ready = true;
    assert(ov_senslink_wait() == 30 && !ov_senslink_get(34, 101)[0]);
    assert(ov_senslink_set(34, 101, "gravel") && ov_senslink_set(34, 202, "a1"));
    assert(ov_senslink_act(34, 101) == 1 && ov_senslink_act(34, 202) == 2 && ov_senslink_act(120, 101) == -1);
    assert(ov_senslink_set(34, 101, "road") && ov_senslink_act(34, 101) == 0);
    s_p[0].hidden = 1;                                         /* not on Home: not offered, but not forgotten */
    assert(ov_senslink_act(34, 101) == -1);
    s_p[0].hidden = 0;
    assert(ov_senslink_act(34, 101) == 0);
    s_np = 2;                                                  /* the activity was deleted */
    assert(ov_senslink_act(34, 202) == -1);
    assert(ov_senslink_set(34, 202, NULL) && !ov_senslink_get(34, 202)[0] && ov_senslink_act(34, 101) == 0);
    assert(ov_senslink_set(34, 202, ""));                      /* none already */

    /* a full list: links of sensors that are gone make room */
    for (uint16_t k = 0; k < CFG_MAX_SENSORS - 1; k++) assert(ov_senslink_set(120, k, "road"));
    s_cfg.nsensors = 1;
    s_cfg.sensors[0] = (cfg_sensor_t){ .dev_type = 34, .dev_num = 101 };
    assert(ov_senslink_set(34, 303, "gravel"));
    assert(ov_senslink_act(34, 303) == 1 && ov_senslink_act(34, 101) == 0 && ov_senslink_act(120, 3) == -1);

    ov_senslink_set_wait(-5);
    assert(ov_senslink_wait() == 0);
    ov_senslink_set_wait(999);
    assert(ov_senslink_wait() == OV_SENSLINK_WAIT_MAX);
    ov_senslink_set_wait(60);
    assert(ov_senslink_set(34, 101, "gravel"));
    s_fail = true;
    assert(!ov_senslink_set(34, 101, "road"));
    /* the next start reads it */
    char path[256], cmd[600];
    snprintf(path, sizeof path, "%s.bin", argv[0]);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(s_saved, 1, s_len, f) == s_len);
    fclose(f);
    snprintf(cmd, sizeof cmd, "'%s' '%s' && '%s' '%s' bad", argv[0], path, argv[0], path);
    assert(system(cmd) == 0);
    puts("PASS: activity of a sensor");
    return 0;
}
