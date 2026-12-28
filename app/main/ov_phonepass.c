/* openvelo: see ov_phonepass.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_random.h"
#include "ov_phonepass.h"
#include "ov_store.h"

#define STORE_NAME "phonepass"

static const char k_chars[] = "abcdefghjkmnpqrstuvwxyz23456789";   /* no i, l, o, 0, 1: read on the screen, typed on the phone */

typedef struct {
    uint8_t version;                 /* 1 */
    char pass[OV_PHONEPASS_LEN + 1]; /* "" = new at every start */
} state_t;

static state_t s_state;
static bool s_loaded;

static bool valid(const state_t *t)
{
    if (t->version != 1 || t->pass[OV_PHONEPASS_LEN]) return false;
    size_t n = strlen(t->pass);
    return !n || (n == OV_PHONEPASS_LEN && strspn(t->pass, k_chars) == n);
}

/* false: the card is not ready or cannot be read; asked again the next time */
static bool load(void)
{
    if (s_loaded) return true;
    state_t t;
    bool failed;
    size_t n = ov_store_load_checked(STORE_NAME, &t, sizeof t, &failed);
    if (failed) return false;
    if (n != sizeof t || !valid(&t)) t = (state_t){ .version = 1 };
    s_state = t;
    s_loaded = true;
    return true;
}

bool ov_phonepass_fixed(void) { return load() && s_state.pass[0]; }

bool ov_phonepass_set_fixed(bool on)
{
    if (!load()) return false;
    state_t t = { .version = 1 };
    for (int i = 0; on && i < OV_PHONEPASS_LEN; i++) t.pass[i] = k_chars[esp_random() % (sizeof k_chars - 1)];
    if (!ov_store_save(STORE_NAME, &t, sizeof t)) return false;
    s_state = t;
    return true;
}

void ov_phonepass_get(char out[OV_PHONEPASS_LEN + 1])
{
    if (ov_phonepass_fixed()) memcpy(out, s_state.pass, sizeof s_state.pass);
    /* random once the radio is on; before that esp_random() is only pseudo random, enough for a short window */
    else snprintf(out, OV_PHONEPASS_LEN + 1, "%08lu", (unsigned long)(esp_random() % 100000000u));
}
