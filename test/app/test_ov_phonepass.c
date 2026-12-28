/* Host test of app/main/ov_phonepass.c against a card in memory. SPDX-License-Identifier: GPL-3.0-or-later
 * The module is included, to start it again as after a power off. */
#include <assert.h>
#include <stdlib.h>
#include "ov_phonepass.c"

static unsigned char s_card[64];
static size_t s_len;
static bool s_ready, s_full;

size_t ov_store_load_checked(const char *name, void *data, size_t size, bool *failed)
{
    assert(!strcmp(name, "phonepass"));
    *failed = !s_ready;
    if (*failed || !s_len || s_len > size) return 0;
    memcpy(data, s_card, s_len);
    return s_len;
}
bool ov_store_save(const char *name, const void *data, size_t len)
{
    assert(!strcmp(name, "phonepass") && len <= sizeof s_card);
    if (!s_ready || s_full) return false;
    memcpy(s_card, data, len);
    s_len = len;
    return true;
}
uint32_t esp_random(void) { return ((uint32_t)rand() << 16) ^ (uint32_t)rand(); }

static void restart(void)
{
    memset(&s_state, 0, sizeof s_state);
    s_loaded = false;
}
static bool digits(const char *p) { return strlen(p) == 8 && strspn(p, "0123456789") == 8; }

int main(void)
{
    char a[OV_PHONEPASS_LEN + 1], b[OV_PHONEPASS_LEN + 1];

    ov_phonepass_get(a);                         /* no card: the phone page works, nothing can be fixed */
    assert(digits(a) && !ov_phonepass_fixed() && !ov_phonepass_set_fixed(true) && !ov_phonepass_fixed());

    s_ready = true;                              /* nothing saved: new at every start, as always */
    ov_phonepass_get(a);
    ov_phonepass_get(b);
    assert(digits(a) && digits(b) && strcmp(a, b) && !ov_phonepass_fixed());

    s_full = true;                               /* not saved: not in use either */
    assert(!ov_phonepass_set_fixed(true) && !ov_phonepass_fixed());
    s_full = false;

    assert(ov_phonepass_set_fixed(true) && ov_phonepass_fixed());
    ov_phonepass_get(a);
    ov_phonepass_get(b);
    assert(strlen(a) == OV_PHONEPASS_LEN && !strcmp(a, b));
    restart();
    s_ready = false;                             /* asked before the card is there: found again later */
    assert(!ov_phonepass_fixed());
    s_ready = true;
    ov_phonepass_get(b);
    assert(ov_phonepass_fixed() && !strcmp(a, b));

    s_full = true;                               /* switching off fails: the same password goes on */
    assert(!ov_phonepass_set_fixed(false) && ov_phonepass_fixed());
    s_full = false;
    assert(ov_phonepass_set_fixed(false) && !ov_phonepass_fixed());
    ov_phonepass_get(b);
    assert(digits(b));
    restart();
    assert(!ov_phonepass_fixed());
    assert(ov_phonepass_set_fixed(true));        /* off and on: another one */
    ov_phonepass_get(b);
    assert(strlen(b) == OV_PHONEPASS_LEN && strcmp(a, b));

    memset(s_card + 1, 'O', OV_PHONEPASS_LEN + 1);   /* a file that is not ours: as if there were none */
    restart();
    assert(!ov_phonepass_fixed());

    puts("test_ov_phonepass: ok");
    return 0;
}
