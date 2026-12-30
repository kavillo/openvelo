/* Host test of app/main/ov_notelog.c. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_notelog.h"

#define NOW 1798652701u
#define WA "net.whatsapp.WhatsApp"
static ov_note_t mem[OV_NOTELOG_MAX];
static uint8_t file[OV_NOTELOG_FILE_MAX];

static bool add(const char *app, const char *title, const char *text, uint32_t at, uint32_t now)
{
    ov_notify_t n = { .id = 1 };
    snprintf(n.app, sizeof n.app, "%s", app);
    return ov_notelog_add(&n, title, text, at, now);
}
static bool is(int i, const char *title) { const ov_note_t *e = ov_notelog_get(i); return e && !strcmp(e->title, title); }

static void list_cases(void)
{
    ov_notelog_init(NULL);
    assert(!add("a", "t", "x", NOW, NOW) && !ov_notelog_count());
    ov_notelog_init(mem);
    assert(add("a", "one", "x", NOW - 100, NOW) && add("a", "three", "x", 0, NOW) && add("a", "two", "x", NOW - 50, NOW));
    assert(is(0, "three") && is(1, "two") && is(2, "one") && !ov_notelog_get(3) && !ov_notelog_get(-1));
    /* given again when the phone comes back; another text or time is another one; nothing readable */
    uint32_t rev = ov_notelog_rev();
    assert(rev && !add("a", "one", "x", NOW - 100, NOW) && ov_notelog_count() == 3);
    assert(add("a", "one", "y", NOW - 100, NOW) && add("a", "one", "x", NOW - 99, NOW));
    assert(!add("a", "\xF0\x9F\x99\x88", "", NOW, NOW) && !add("a", "", "", NOW, NOW) && ov_notelog_count() == 5);
    /* a whole long text */
    char big[1200]; memset(big, 'b', sizeof big); big[1000] = 0;
    assert(add("a", "long", big, NOW + 1, NOW) && !strcmp(ov_notelog_get(0)->text, big));
    /* 24 hours */
    assert(!add("a", "old", "x", NOW - 86400, NOW) && add("a", "just", "x", NOW - 86399, NOW) && is(6, "just"));
    ov_notelog_expire(0); assert(ov_notelog_count() == 7);
    ov_notelog_expire(NOW); assert(ov_notelog_count() == 7);
    ov_notelog_expire(NOW + 1); assert(ov_notelog_count() == 6 && !is(6, "just"));
    /* read, names, key */
    assert(ov_notelog_unseen() == 6); ov_notelog_seen(); assert(!ov_notelog_unseen());
    rev = ov_notelog_rev(); ov_notelog_seen(); ov_notelog_set_name("b", "B"); assert(ov_notelog_rev() == rev);
    ov_notelog_set_name("a", "App"); assert(ov_notelog_rev() != rev && !strcmp(ov_notelog_get(3)->name, "App"));
    uint32_t key = ov_notelog_get(0)->key;
    assert(ov_notelog_find(key) == ov_notelog_get(0) && !ov_notelog_find(key + 100));
    ov_notelog_expire(NOW + 2 * 86400); assert(!ov_notelog_count() && !ov_notelog_find(key) && !mem[0].text[0]);

    /* the clock comes later: the day starts then, and the order holds */
    assert(add("a", "undated 1", "x", 0, 0) && add("a", "dated", "x", NOW - 10, 0) && add("a", "undated 2", "x", 0, 0));
    ov_notelog_expire(NOW);
    assert(is(2, "dated") && is(1, "undated 1") && is(0, "undated 2") && ov_notelog_get(0)->at == NOW);
    ov_notelog_clear();

    /* full: the oldest goes, also for one that arrives late; one older than all is not taken, one already there takes no place */
    char t[16];
    for (uint32_t i = 0; i < OV_NOTELOG_MAX + 5; i++) { snprintf(t, sizeof t, "%u", (unsigned)i); assert(add("a", t, "x", NOW + i * 10, NOW)); }
    assert(ov_notelog_count() == OV_NOTELOG_MAX && is(OV_NOTELOG_MAX - 1, "5") && is(0, "54"));
    assert(!add("a", "20", "x", NOW + 200, NOW) && is(OV_NOTELOG_MAX - 1, "5"));
    assert(!add("a", "z", "x", NOW, NOW) && add("a", "z", "x", NOW + 55, NOW) && is(OV_NOTELOG_MAX - 1, "z") && is(OV_NOTELOG_MAX - 2, "6"));
}

static void file_cases(void)
{
    /* 50 full ones fit */
    char title[300], text[1200];
    ov_notelog_clear();
    memset(title, 't', 299); title[299] = 0; memset(text, 'x', 1199); text[1199] = 0;
    for (uint32_t i = 0; i < OV_NOTELOG_MAX; i++) assert(add("an.app.with.a.name.that.is.as.long.as.it.can.be.now", title, text, NOW + i, NOW));
    size_t n = ov_notelog_encode(file, sizeof file);
    assert(n && n <= sizeof file && !ov_notelog_encode(file, sizeof file - 1));
    ov_notelog_init(mem);
    assert(ov_notelog_decode(file, n) && ov_notelog_count() == OV_NOTELOG_MAX && strlen(ov_notelog_get(0)->text) == OV_NOTELOG_TEXT - 1);
    ov_notelog_clear();
    assert(ov_notelog_encode(file, sizeof file) == 12 && ov_notelog_decode(file, 12) && !ov_notelog_count());
    add("a", "one", "x", NOW, NOW); ov_notelog_seen(); add("b", "two", "y", NOW + 1, NOW);
    n = ov_notelog_encode(file, sizeof file);
    ov_notelog_clear(); add("c", "new", "z", NOW + 2, NOW); add("b", "two", "y", NOW + 1, NOW);
    assert(ov_notelog_decode(file, n) && ov_notelog_count() == 3 && is(0, "new") && is(1, "two") && is(2, "one") && ov_notelog_unseen() == 2);
    ov_notelog_clear();
    for (size_t i = 0; i < n; i++) {                /* damaged anywhere, or cut short: nothing is taken */
        file[i] ^= 0x10; assert(!ov_notelog_decode(file, n) && !ov_notelog_count()); file[i] ^= 0x10;
        assert(!ov_notelog_decode(file, i) && !ov_notelog_count());
    }
    assert(ov_notelog_decode(file, n) && ov_notelog_count() == 2);
}

static bool allow(ov_noteapps_t *a, const char *id, const char *name, bool call) { bool c; return ov_noteapps_allow(a, id, name, call, &c); }

static void app_cases(void)
{
    static ov_noteapps_t a, b;
    static char out[OV_NOTEAPPS_FILE_MAX];
    bool c;
    ov_noteapps_default(&a);
    assert(allow(&a, "x.y", "", false) && a.n == 2 && !a.app[1].on && allow(&a, "com.apple.mobilephone", "", true) && a.n == 2);
    a.chosen_only = true;
    assert(allow(&a, WA, "", false) && allow(&a, "WhatsApp", "", false) && a.n == 2);   /* iPhone and Android */
    assert(!allow(&a, "x.y", "", false) && !allow(&a, "", "", false) && allow(&a, "com.apple.mobilephone", "", true));
    a.calls = false; assert(!allow(&a, "com.apple.mobilephone", "", true) && a.n == 2);
    assert(!ov_noteapps_allow(&a, "new.app", "New", false, &c) && c && a.n == 3);        /* met: in the list, off */
    assert(!ov_noteapps_allow(&a, "new.app", "New", false, &c) && !c);
    a.app[2].on = true; assert(allow(&a, "new.app", "New", false));
    assert(ov_noteapps_set_name(&a, "x.y", "Y") && !ov_noteapps_set_name(&a, "x.y", "Y") && !ov_noteapps_set_name(&a, "x.y", "") && !ov_noteapps_set_name(&a, "no", "N"));
    /* full: the first that is off gives its place, a chosen one never */
    char id[24];
    for (int i = 0; i < OV_NOTEAPPS_MAX; i++) { snprintf(id, sizeof id, "f.%d", i); allow(&a, id, "", false); }
    assert(a.n == OV_NOTEAPPS_MAX && !strcmp(a.app[0].id, WA) && !strcmp(a.app[1].id, "new.app") && !strcmp(a.app[a.n - 1].id, id));
    for (int i = 0; i < a.n; i++) a.app[i].on = true;
    assert(!ov_noteapps_allow(&a, "one.more", "", false, &c) && !c && a.n == OV_NOTEAPPS_MAX);
    /* the file */
    for (int i = 0; i < a.n; i++) { memset(a.app[i].id, 'a' + i, OV_NOTIFY_APP_MAX - 1); memset(a.app[i].name, 'A' + i, OV_NOTIFY_APP_MAX - 1); }
    a.app[3].on = false; a.app[4].name[0] = 0;
    memset(a.app[4].name, 0, sizeof a.app[4].name);
    size_t n = ov_noteapps_encode(&a, out, sizeof out);
    assert(n && ov_noteapps_decode(&b, out, n) && !memcmp(&a, &b, sizeof a));
    assert(!ov_noteapps_encode(&a, out, 200));
    n = ov_noteapps_encode(&a, out, sizeof out);
    for (size_t i = 0; i < n; i++) {                /* cut short: whole lines only */
        ov_noteapps_default(&b);
        if (ov_noteapps_decode(&b, out, i)) assert(b.n < a.n && b.chosen_only && !b.calls); else assert(b.n == 1 && b.app[0].on);
    }
    assert(!ov_noteapps_decode(&b, "something else, long enough to be read as ours", 46));
}

int main(void)
{
    list_cases();
    file_cases();
    app_cases();
    puts("PASS: ov_notelog (24 hours, order, limits, file, chosen apps)");
    return 0;
}
