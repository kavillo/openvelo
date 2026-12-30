/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_notify.h"
#include "ov_czech.h"
#include <stdio.h>
#include <string.h>

/* Strict UTF-8 decoder: returns the number of bytes used (>= 1); *cp = 0xFFFFFFFF for an invalid sequence. */
static size_t decode(const unsigned char *s, size_t n, uint32_t *cp)
{
    unsigned char c = s[0];
    *cp = 0xFFFFFFFFu;
    if (c < 0x80) { *cp = c; return 1; }
    size_t len = c >= 0xF0 && c <= 0xF4 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 ? 2 : 0;
    if (c > 0xF4 || !len || len > n) return 1;
    uint32_t v = c & (len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07);
    for (size_t i = 1; i < len; i++) {
        if ((s[i] & 0xC0) != 0x80) return 1;
        v = (v << 6) | (s[i] & 0x3F);
    }
    if ((len == 3 && v < 0x800) || (len == 4 && v < 0x10000) || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return 1;
    *cp = v;
    return len;
}

/* What a code point becomes: 0 drop, 1 keep as it is, 2 replace by *rep, 3 blank. */
static int rule(uint32_t cp, const char **rep)
{
    if (cp == 0xFFFFFFFFu) return 0;
    if (cp == '\t' || cp == '\n' || cp == '\r' || cp == 0x85 || cp == 0xA0 || cp == ' ') return 3;
    if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp < 0xA0)) return 0;
    if (cp < 0x7F) return 1;
    if (cp == 0xAD) return 0;
    if (cp <= 0xFF || ov_czech(cp)) return 1;
    if (cp >= 0x0400 && cp <= 0x045F) return 1;                     /* the Cyrillic of the fonts */
    if ((cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 || cp == 0x202F || cp == 0x205F || cp == 0x3000) return 3;
    *rep = NULL;
    if ((cp >= 0x2010 && cp <= 0x2015) || cp == 0x2212) *rep = "-";
    else if (cp >= 0x2018 && cp <= 0x201B) *rep = "'";
    else if (cp >= 0x201C && cp <= 0x201F) *rep = "\"";
    else if (cp == 0x2022) *rep = "*";
    else if (cp == 0x2026) *rep = "...";
    else if (cp == 0x20AC) *rep = "EUR";
    return *rep ? 2 : 0;                                            /* emoji, marks, CJK, ...: dropped */
}

size_t ov_notify_clean(char *dst, size_t cap, const char *src, size_t max_chars)
{
    if (!dst || !cap) return 0;
    dst[0] = 0;
    if (!src) return 0;
    const unsigned char *s = (const unsigned char *)src;
    size_t n = strlen(src), w = 0, chars = 0;
    size_t lim_c = max_chars > 3 ? max_chars - 3 : 0, lim_b = cap > 4 ? cap - 4 : 0;
    size_t keep = 0;   /* where the text is cut if it does not fit: on a character boundary, with room for "..." */
    bool pending = false, over = false;
    for (size_t i = 0; i < n && !over;) {
        uint32_t cp;
        size_t used = decode(s + i, n - i, &cp);
        const char *rep = NULL, *out = NULL;
        int r = rule(cp, &rep);
        size_t olen = 0;
        if (r == 3) pending = w > 0;
        else if (r == 1) { out = src + i; olen = used; }
        else if (r == 2) { out = rep; olen = strlen(rep); }
        i += used;
        if (!out) continue;
        if (pending) {
            if (w + 1 > cap - 1 || chars + 1 > max_chars) { over = true; break; }
            dst[w++] = ' ';
            chars++;
            pending = false;
            if (chars <= lim_c && w <= lim_b) keep = w;
        }
        size_t step = r == 1 ? olen : 1;   /* a replacement is ASCII: one character for each byte */
        for (size_t k = 0; k < olen; k += step) {
            if (w + step > cap - 1 || chars + 1 > max_chars) { over = true; break; }
            memcpy(dst + w, out + k, step);
            w += step;
            chars++;
            if (chars <= lim_c && w <= lim_b) keep = w;
        }
    }
    if (over) {
        while (keep > 0 && dst[keep - 1] == ' ') keep--;
        w = keep;
        if (cap > w + 3) { memcpy(dst + w, "...", 3); w += 3; }
    }
    memset(dst + w, 0, cap - w);   /* nothing of the rest stays */
    return w;
}

bool ov_notify_make(ov_notify_t *n, uint32_t id, const char *app, const char *title, const char *text)
{
    memset(n, 0, sizeof *n);
    n->id = id;
    ov_notify_clean(n->app, sizeof n->app, app, sizeof n->app - 1);
    ov_notify_clean(n->title, sizeof n->title, title, OV_NOTIFY_TITLE_CH);
    ov_notify_clean(n->text, sizeof n->text, text, OV_NOTIFY_TEXT_CH);
    return n->title[0] || n->text[0];
}

static ov_notify_t s_q[OV_NOTIFY_QUEUE];
static unsigned s_head, s_count;

void ov_notify_push(const ov_notify_t *n)
{
    if (!n) return;
    if (s_count == OV_NOTIFY_QUEUE) {                 /* full: the oldest goes */
        memset(&s_q[s_head], 0, sizeof s_q[0]);
        s_head = (s_head + 1) % OV_NOTIFY_QUEUE;
        s_count--;
    }
    s_q[(s_head + s_count) % OV_NOTIFY_QUEUE] = *n;
    s_count++;
}

bool ov_notify_pop(ov_notify_t *out)
{
    if (!s_count) return false;
    if (out) *out = s_q[s_head];
    memset(&s_q[s_head], 0, sizeof s_q[0]);
    s_head = (s_head + 1) % OV_NOTIFY_QUEUE;
    s_count--;
    return true;
}

unsigned ov_notify_remove(uint32_t id)
{
    ov_notify_t keep[OV_NOTIFY_QUEUE];
    unsigned k = 0, gone = 0;
    for (unsigned i = 0; i < s_count; i++) {
        ov_notify_t *e = &s_q[(s_head + i) % OV_NOTIFY_QUEUE];
        if (e->id == id) gone++; else keep[k++] = *e;
    }
    if (!gone) return 0;
    memset(s_q, 0, sizeof s_q);
    memcpy(s_q, keep, k * sizeof keep[0]);
    memset(keep, 0, sizeof keep);
    s_head = 0;
    s_count = k;
    return gone;
}

void ov_notify_set_name(const char *app, const char *name)
{
    for (unsigned i = 0; i < s_count; i++) {
        ov_notify_t *e = &s_q[(s_head + i) % OV_NOTIFY_QUEUE];
        if (!strcmp(e->app, app)) snprintf(e->name, sizeof e->name, "%s", name);
    }
}

unsigned ov_notify_count(void) { return s_count; }

void ov_notify_clear(void)
{
    memset(s_q, 0, sizeof s_q);
    s_head = s_count = 0;
}
