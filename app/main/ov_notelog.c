/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_notelog.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static ov_note_t *s_n;      /* oldest first */
static int s_count;
static uint32_t s_key, s_rev;

void ov_notelog_init(ov_note_t *mem) { s_n = mem; s_count = 0; s_rev++; }

static void drop_first(int n)
{
    if (n <= 0) return;
    memmove(s_n, s_n + n, (size_t)(s_count - n) * sizeof *s_n);
    s_count -= n;
    memset(s_n + s_count, 0, (size_t)n * sizeof *s_n);
    s_rev++;
}

/* Room for one of this time. NULL: the list is full of newer ones. */
static ov_note_t *place(uint32_t at)
{
    if (s_count == OV_NOTELOG_MAX) {
        if (at < s_n[0].at) return NULL;
        drop_first(1);
    }
    int i = s_count;
    while (i > 0 && s_n[i - 1].at > at) i--;
    memmove(s_n + i + 1, s_n + i, (size_t)(s_count - i) * sizeof *s_n);
    s_count++;
    s_rev++;
    memset(s_n + i, 0, sizeof *s_n);
    s_n[i].at = at;
    s_n[i].key = ++s_key;
    return s_n + i;
}

static void take_out(ov_note_t *e)
{
    int i = (int)(e - s_n);
    memmove(e, e + 1, (size_t)(s_count - i - 1) * sizeof *e);
    memset(s_n + --s_count, 0, sizeof *e);
}

/* The same notification, given again when the phone comes back */
static bool twice(const ov_note_t *e)
{
    for (int i = 0; i < s_count; i++)
        if (s_n + i != e && s_n[i].at == e->at && !strcmp(s_n[i].app, e->app) && !strcmp(s_n[i].title, e->title) && !strcmp(s_n[i].text, e->text)) return true;
    return false;
}

bool ov_notelog_add(const ov_notify_t *n, const char *title, const char *text, uint32_t at, uint32_t now)
{
    if (!at) at = now;
    if (!s_n || (now && at + OV_NOTELOG_KEEP <= now)) return false;
    /* it may be one that is there already: a full list must not lose its oldest for it */
    bool full = s_count == OV_NOTELOG_MAX;
    if (full)
        for (int i = 0; i < s_count; i++)
            if (at && s_n[i].at == at && !strcmp(s_n[i].app, n->app)) {
                char t[OV_NOTELOG_TITLE];
                ov_notify_clean(t, sizeof t, title, sizeof t - 1);
                if (!strcmp(t, s_n[i].title)) return false;
            }
    ov_note_t *e = place(at);
    if (!e) return false;
    snprintf(e->app, sizeof e->app, "%s", n->app);
    snprintf(e->name, sizeof e->name, "%s", n->name);
    ov_notify_clean(e->title, sizeof e->title, title, sizeof e->title - 1);
    ov_notify_clean(e->text, sizeof e->text, text, sizeof e->text - 1);
    if ((e->title[0] || e->text[0]) && !(at && twice(e))) return true;
    take_out(e);
    return false;
}

void ov_notelog_set_name(const char *app, const char *name)
{
    for (int i = 0; i < s_count; i++)
        if (!strcmp(s_n[i].app, app) && strcmp(s_n[i].name, name)) {
            snprintf(s_n[i].name, sizeof s_n[i].name, "%s", name);
            s_rev++;
        }
}

void ov_notelog_expire(uint32_t now)
{
    if (!now) return;
    int n = 0;
    while (n < s_count && s_n[n].at && s_n[n].at + OV_NOTELOG_KEEP <= now) n++;
    drop_first(n);
    bool dated = false;
    for (int i = 0; i < s_count; i++)   /* came before the time was known: its day starts now */
        if (!s_n[i].at) { s_n[i].at = now; dated = true; }
    if (!dated) return;
    s_rev++;
    for (int i = 1; i < s_count; i++)   /* in order again; there are few */
        for (int k = i; k > 0 && s_n[k - 1].at > s_n[k].at; k--)
            for (size_t b = 0; b < sizeof *s_n; b++) {
                uint8_t *x = (uint8_t *)&s_n[k - 1] + b, *y = (uint8_t *)&s_n[k] + b, t = *x;
                *x = *y; *y = t;
            }
}

void ov_notelog_clear(void) { drop_first(s_count); }

void ov_notelog_seen(void)
{
    if (!ov_notelog_unseen()) return;
    for (int i = 0; i < s_count; i++) s_n[i].seen = true;
    s_rev++;
}
int ov_notelog_count(void) { return s_count; }
int ov_notelog_unseen(void)
{
    int n = 0;
    for (int i = 0; i < s_count; i++) n += !s_n[i].seen;
    return n;
}
const ov_note_t *ov_notelog_get(int i) { return i >= 0 && i < s_count ? &s_n[s_count - 1 - i] : NULL; }
const ov_note_t *ov_notelog_find(uint32_t key)
{
    for (int i = 0; i < s_count; i++) if (s_n[i].key == key) return &s_n[i];
    return NULL;
}
uint32_t ov_notelog_rev(void) { return s_rev; }

/* ---- the file: "OVN1", length and check of what follows; then for each: time, seen, four texts with their length ---- */
#define HEAD 12
static uint32_t check(const uint8_t *p, size_t n)   /* FNV-1a */
{
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

size_t ov_notelog_encode(uint8_t *out, size_t cap)
{
    if (cap < OV_NOTELOG_FILE_MAX) return 0;
    uint8_t *p = out + HEAD;
    for (int i = 0; i < s_count; i++) {
        const char *t[] = { s_n[i].app, s_n[i].name, s_n[i].title, s_n[i].text };
        put32(p, s_n[i].at);
        p[4] = s_n[i].seen;
        p += 5;
        for (int k = 0; k < 4; k++) {
            size_t l = strlen(t[k]);
            p[0] = (uint8_t)l; p[1] = (uint8_t)(l >> 8);
            memcpy(p + 2, t[k], l);
            p += 2 + l;
        }
    }
    size_t len = (size_t)(p - out) - HEAD;
    memcpy(out, "OVN1", 4);
    put32(out + 4, (uint32_t)len);
    put32(out + 8, check(out + HEAD, len));
    return HEAD + len;
}

bool ov_notelog_decode(const uint8_t *p, size_t len)
{
    if (!s_n || len < HEAD || memcmp(p, "OVN1", 4) || get32(p + 4) != len - HEAD || get32(p + 8) != check(p + HEAD, len - HEAD)) return false;
    const uint8_t *end = p + len;
    for (p += HEAD; end - p >= 5;) {
        ov_note_t *e = place(get32(p));
        if (e) e->seen = p[4];
        p += 5;
        for (int k = 0; k < 4; k++) {
            size_t l = end - p < 2 ? 0 : (size_t)(p[0] | p[1] << 8);
            if (end - p < 2 || l > (size_t)(end - p - 2)) { if (e) take_out(e); return false; }
            if (e) {
                char *dst = k == 0 ? e->app : k == 1 ? e->name : k == 2 ? e->title : e->text;
                size_t max = (k < 2 ? OV_NOTIFY_APP_MAX : k == 2 ? OV_NOTELOG_TITLE : OV_NOTELOG_TEXT) - 1;
                memcpy(dst, p + 2, l < max ? l : max);   /* the place was wiped: the NUL is there */
            }
            p += 2 + l;
        }
        if (e && e->at && twice(e)) take_out(e);
    }
    return true;
}

/* ---- which apps ---- */
#define WHATSAPP "net.whatsapp.WhatsApp"

void ov_noteapps_default(ov_noteapps_t *a)
{
    memset(a, 0, sizeof *a);
    a->calls = true;
    a->n = 1;
    a->app[0].on = true;
    strcpy(a->app[0].id, WHATSAPP);
    strcpy(a->app[0].name, "WhatsApp");
}

/* Android gives the name: the same place as on an iPhone */
static const char *one_id(const char *id) { return strcasecmp(id, "WhatsApp") ? id : WHATSAPP; }

static ov_noteapp_t *app_of(ov_noteapps_t *a, const char *id)
{
    id = one_id(id);
    for (int i = 0; i < a->n; i++) if (!strcmp(a->app[i].id, id)) return &a->app[i];
    return NULL;
}

bool ov_noteapps_set_name(ov_noteapps_t *a, const char *id, const char *name)
{
    ov_noteapp_t *e = app_of(a, id);
    if (!e || !name[0] || !strcmp(e->name, name)) return false;
    snprintf(e->name, sizeof e->name, "%s", name);
    return true;
}

bool ov_noteapps_allow(ov_noteapps_t *a, const char *id, const char *name, bool call, bool *changed)
{
    *changed = false;
    if (call) return !a->chosen_only || a->calls;   /* has its own switch */
    if (!id[0]) return !a->chosen_only;
    ov_noteapp_t *e = app_of(a, id);
    if (e) {
        *changed = ov_noteapps_set_name(a, id, name);
        return !a->chosen_only || e->on;
    }
    if (a->n == OV_NOTEAPPS_MAX) {   /* the first one that is off gives its place */
        int i = 0;
        while (i < a->n && a->app[i].on) i++;
        if (i == a->n) return !a->chosen_only;
        memmove(&a->app[i], &a->app[i + 1], (size_t)(a->n - i - 1) * sizeof a->app[0]);
        a->n--;
    }
    e = &a->app[a->n++];
    memset(e, 0, sizeof *e);
    snprintf(e->id, sizeof e->id, "%s", id);
    snprintf(e->name, sizeof e->name, "%s", name);
    *changed = true;
    return !a->chosen_only;
}

size_t ov_noteapps_encode(const ov_noteapps_t *a, char *out, size_t cap)
{
    size_t n = (size_t)snprintf(out, cap, "openvelo-notify 1\nchosen %d\ncalls %d\n", a->chosen_only, a->calls);
    for (int i = 0; i < a->n && n < cap; i++)
        n += (size_t)snprintf(out + n, cap - n, "%c\t%s\t%s\n", a->app[i].on ? '+' : '-', a->app[i].id, a->app[i].name);
    return n < cap ? n : 0;
}

bool ov_noteapps_decode(ov_noteapps_t *a, const char *text, size_t len)
{
    static const char head[] = "openvelo-notify 1\nchosen ";
    size_t h = sizeof head - 1;
    if (len < h + 10 || memcmp(text, head, h) || memcmp(text + h + 1, "\ncalls ", 7) || text[h + 9] != '\n') return false;
    memset(a, 0, sizeof *a);
    a->chosen_only = text[h] == '1';
    a->calls = text[h + 8] == '1';
    const char *p = text + h + 10, *end = text + len;
    while (p < end && a->n < OV_NOTEAPPS_MAX) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        if (!nl) break;                         /* a line cut short is not taken */
        const char *id = p + 2, *tab = nl - p > 3 && p[1] == '\t' ? memchr(id, '\t', (size_t)(nl - id)) : NULL;
        if (tab && tab > id) {
            ov_noteapp_t *e = &a->app[a->n++];
            e->on = p[0] == '+';
            snprintf(e->id, sizeof e->id, "%.*s", (int)(tab - id), id);
            snprintf(e->name, sizeof e->name, "%.*s", (int)(nl - tab - 1), tab + 1);
        }
        p = nl + 1;
    }
    return true;
}
