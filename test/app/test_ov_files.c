/* Host test of app/main/ov_files.c: a phone that follows the description in ov_files.h, real files in a temporary folder.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ov_files.h"

static char s_root[] = "/tmp/ov_files_XXXXXX", s_rides[64], s_routes[64], s_part[80];
static ov_files_result_t s_state;
static size_t s_packet = 253;
static uint32_t s_now;
static int s_jam;              /* every n-th packet finds no room */

/* ---- what reaches the phone ---- */
static struct { uint8_t m[128]; size_t n; } s_ctl[64];
static int s_nctl;
static uint8_t *s_got;
static uint32_t s_ngot, s_from, s_acked;
static void on_control(const uint8_t *m, size_t n) { assert(n <= sizeof s_ctl[0].m && s_nctl < 64); memcpy(s_ctl[s_nctl].m, m, n); s_ctl[s_nctl++].n = n; }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static bool on_data(const uint8_t *m, size_t n)
{
    static int k;
    if (s_jam && ++k % s_jam == 0) return false;
    assert(n > 4 && n <= s_packet && get32(m) == s_from + s_ngot);
    memcpy(s_got + s_ngot, m + 4, n - 4);
    s_ngot += (uint32_t)n - 4;
    assert(s_from + s_ngot - s_acked <= OV_FILES_WINDOW);
    return true;
}
static ov_files_result_t state(void) { return s_state; }
static bool routes_ready(void) { return mkdir(s_routes, 0775) == 0 || access(s_routes, W_OK) == 0; }
static size_t packet(void) { return s_packet; }
static const char *fallback(void) { return "route"; }

/* ---- the phone ---- */
static void cmd(uint8_t op, uint8_t tag, const void *arg, size_t n)
{
    uint8_t m[512] = { op, tag };
    memcpy(m + 2, arg, n);
    s_nctl = 0;
    ov_files_on_control(m, n + 2, s_now);
}
static ov_files_result_t get(uint8_t tag, uint32_t start, const char *name)
{
    uint8_t a[300];
    put32(a, start);
    memcpy(a + 4, name, strlen(name));
    s_ngot = 0;
    s_from = s_acked = start;
    cmd(OV_FILES_GET, tag, a, 4 + strlen(name));
    assert(s_nctl == 1 && s_ctl[0].m[0] == OV_FILES_GET && s_ctl[0].m[1] == tag);
    return s_ctl[0].m[2];
}
static void ack(uint8_t tag, uint32_t at) { uint8_t a[4]; put32(a, at); s_acked = at; cmd(OV_FILES_ACK, tag, a, 4); }
/* takes all that comes, up to `stop` bytes; the result of DONE, -1 when it stopped before */
static int take(uint8_t tag, uint32_t stop)
{
    s_nctl = 0;
    for (int i = 0; i < 1000000; i++) {
        s_now++;
        bool again = ov_files_step(s_now);
        if (s_nctl) { assert(s_nctl == 1 && s_ctl[0].m[0] == OV_FILES_DONE && s_ctl[0].m[1] == tag && !ov_files_active()); return s_ctl[0].m[2]; }
        if (s_ngot >= stop) return -1;
        if (!again) ack(tag, s_from + s_ngot);
    }
    assert(!"never ends");
}
static ov_files_result_t put(uint8_t tag, const uint8_t *d, uint32_t size, uint32_t crc, const char *name, uint32_t *start)
{
    (void)d;
    uint8_t a[300];
    put32(a, size);
    put32(a + 4, crc);
    memcpy(a + 8, name, strlen(name));
    cmd(OV_FILES_PUT, tag, a, 8 + strlen(name));
    assert(s_nctl == 1 && s_ctl[0].m[0] == OV_FILES_PUT && s_ctl[0].m[1] == tag);
    if (s_ctl[0].m[2] == OV_FILES_OK) *start = get32(s_ctl[0].m + 3);
    return s_ctl[0].m[2];
}
/* sends d from `at` up to `stop`; the result of DONE, -1 while the transfer goes on. Never past the window. */
static int give(uint8_t tag, const uint8_t *d, uint32_t at, uint32_t stop, char *name)
{
    uint32_t acked = at;
    s_nctl = 0;
    for (;;) {
        for (int i = 0; i < s_nctl; i++) {
            const uint8_t *m = s_ctl[i].m;
            assert(m[1] == tag);
            if (m[0] == OV_FILES_ACK) { acked = get32(m + 2); assert(s_ctl[i].n == 6 && acked <= at); continue; }
            assert(m[0] == OV_FILES_DONE && i == s_nctl - 1);
            if (name) { memcpy(name, m + 3, s_ctl[i].n - 3); name[s_ctl[i].n - 3] = 0; }
            return m[2];
        }
        s_nctl = 0;
        if (at < stop) {
            uint32_t n = (uint32_t)s_packet - 4;
            if (n > stop - at) n = stop - at;
            assert(at + n - acked <= OV_FILES_WINDOW);   /* the ACKs come often enough */
            uint8_t m[256];
            put32(m, at);
            memcpy(m + 4, d + at, n);
            ov_files_on_data(m, n + 4, ++s_now);
            at += n;
        }
        ov_files_step(++s_now);
        if (at == stop && !s_nctl) return -1;
    }
}

/* ---- files ---- */
static void save(const char *dir, const char *name, const void *d, size_t n)
{
    char p[160];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    assert(f && fwrite(d, 1, n, f) == n && fclose(f) == 0);
}
static bool same(const char *name, const uint8_t *d, size_t n)
{
    char p[160];
    snprintf(p, sizeof p, "%s/%s", s_routes, name);
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    uint8_t *b = malloc(n + 1);
    bool ok = fread(b, 1, n + 1, f) == n && !memcmp(b, d, n);
    fclose(f);
    free(b);
    return ok;
}
static uint8_t *noise(size_t n) { uint8_t *d = malloc(n); for (size_t i = 0; i < n; i++) d[i] = (uint8_t)rand(); return d; }

#define RIDE "20261227-081500.fit"
#define RIDE_SIZE 60001u

static void rides(const uint8_t *ride)
{
    /* the list: newest first, without the open one and what is not a ride */
    static const uint8_t open_fit[20] = { 14, 0x20, 0, 0, 0, 0, 0, 0, '.', 'F', 'I', 'T' };
    s_ngot = s_from = s_acked = 0;
    cmd(OV_FILES_LIST, 1, "", 0);
    assert(s_nctl == 1 && s_ctl[0].n == 9 && s_ctl[0].m[2] == OV_FILES_OK && s_ctl[0].m[3] == 0);
    assert(take(1, 9999) == OV_FILES_OK && s_ngot == 0);   /* no ride */
    save(s_rides, RIDE, ride, RIDE_SIZE);
    save(s_rides, "20261228-081500.fit", open_fit, sizeof open_fit);
    save(s_rides, "notes.txt", "x", 1);
    save(s_rides, "20261229-081500.fit", ride, 300);
    cmd(OV_FILES_LIST, 2, "", 0);
    assert(s_ctl[0].m[3] == 2 && get32(s_ctl[0].m + 5) == 48);
    assert(take(2, 9999) == OV_FILES_OK && s_ngot == 48);
    assert(get32(s_got) == 300 && s_got[4] == 19 && !memcmp(s_got + 5, "20261229-081500.fit", 19));
    assert(get32(s_got + 24) == RIDE_SIZE && !memcmp(s_got + 29, RIDE, 19));

    /* a ride, with every size of packet and a radio that is often full */
    static const size_t sizes[] = { 20, 23, 100, 182, 253 };
    for (size_t i = 0; i < 5; i++)
        for (s_jam = 0; s_jam < 4; s_jam += 3) {
            s_packet = sizes[i];
            assert(get(3, 0, RIDE) == OV_FILES_OK);
            assert(get32(s_ctl[0].m + 3) == RIDE_SIZE && get32(s_ctl[0].m + 7) == ov_files_crc32(0, ride, RIDE_SIZE));
            assert(take(3, UINT32_MAX) == OV_FILES_OK && s_ngot == RIDE_SIZE && !memcmp(s_got, ride, RIDE_SIZE));
        }
    s_jam = 0;
    s_packet = 253;

    /* the link goes, the ride goes on from where it was */
    assert(get(4, 0, RIDE) == OV_FILES_OK && take(4, 20000) == -1);
    uint32_t at = s_ngot;
    ov_files_drop();
    assert(!ov_files_active() && get(5, at, RIDE) == OV_FILES_OK);
    assert(take(5, UINT32_MAX) == OV_FILES_OK && at + s_ngot == RIDE_SIZE && !memcmp(s_got, ride + at, s_ngot));
    assert(get(5, RIDE_SIZE, RIDE) == OV_FILES_OK && take(5, 1) == OV_FILES_OK);
    assert(get(5, RIDE_SIZE + 1, RIDE) == OV_FILES_BAD_CMD);

    /* the phone does not confirm: a window and no more, then it is over */
    assert(get(6, 0, RIDE) == OV_FILES_OK);
    while (ov_files_step(s_now)) {}
    assert(s_ngot <= OV_FILES_WINDOW && s_ngot > OV_FILES_WINDOW - 253);
    uint32_t one = s_ngot;
    ack(9, one);                                       /* tag of another transfer, then a position never sent */
    ack(6, one + 1);
    assert(!ov_files_step(s_now) && s_ngot == one);
    assert(get(7, 0, RIDE) == OV_FILES_BUSY && ov_files_active());
    s_nctl = 0;
    ov_files_step(s_now + OV_FILES_QUIET_MS + 1);
    assert(s_nctl == 1 && s_ctl[0].m[2] == OV_FILES_QUIET && !ov_files_active());

    /* what the phone may not have */
    assert(get(8, 0, "20261228-081500.fit") == OV_FILES_NOT_FOUND);
    assert(get(8, 0, "20250101-000000.fit") == OV_FILES_NOT_FOUND);
    assert(get(8, 0, "../secret.fit") == OV_FILES_NOT_FOUND);
    assert(get(8, 0, "notes.txt") == OV_FILES_NOT_FOUND && !ov_files_active());

    /* a ride starts */
    s_state = OV_FILES_RIDING;
    assert(get(9, 0, RIDE) == OV_FILES_RIDING);
    s_state = OV_FILES_OK;
    assert(get(9, 0, RIDE) == OV_FILES_OK && take(9, 5000) == -1);
    s_state = OV_FILES_RIDING;
    assert(take(9, UINT32_MAX) == OV_FILES_RIDING);
    s_state = OV_FILES_OK;

    /* more rides than the list holds: the newest */
    for (int i = 0; i < 230; i++) {
        char n[32];
        snprintf(n, sizeof n, "2025%04d-000000.fit", (i * 77) % 230);
        save(s_rides, n, "x", 1);
    }
    s_ngot = s_from = s_acked = 0;
    cmd(OV_FILES_LIST, 10, "", 0);
    assert(s_ctl[0].m[3] + 256 * s_ctl[0].m[4] == OV_FILES_MAX_LIST - 1);   /* the open one took a place */
    assert(take(10, 99999) == OV_FILES_OK && s_ngot == 24 * (OV_FILES_MAX_LIST - 1));
    for (uint32_t i = 24; i < s_ngot; i += 24) assert(memcmp(s_got + i - 24 + 5, s_got + i + 5, 19) > 0);
    assert(!memcmp(s_got + s_ngot - 19, "20250033-000000.fit", 19));
}

static void routes(void)
{
    enum { SIZE = 50000 };
    uint8_t *r = noise(SIZE);
    for (int i = 0; i < SIZE; i++) if (!r[i]) r[i] = 1;
    memcpy(r + 100, "<gpx ", 5);
    uint32_t crc = ov_files_crc32(0, r, SIZE), at = 1;
    char name[64], got[64];

    static const size_t sizes[] = { 20, 182, 253 };
    for (int i = 0; i < 3; i++) {   /* the same name: never over the one there is */
        s_packet = sizes[i];
        assert(put(1, r, SIZE, crc, "Giro del lago.gpx", &at) == OV_FILES_OK && at == 0);
        assert(!ov_files_take_route(got, sizeof got));
        assert(give(1, r, 0, SIZE, name) == OV_FILES_OK);
        assert(!strcmp(name, i == 0 ? "Giro del lago.gpx" : i == 1 ? "Giro del lago-2.gpx" : "Giro del lago-3.gpx") && same(name, r, SIZE));
        assert(ov_files_take_route(got, sizeof got) && !strcmp(got, name) && !ov_files_take_route(got, sizeof got));
        assert(access(s_part, F_OK) != 0);
    }
    assert(put(1, r, SIZE, crc, "../../config/x.gpx", &at) == OV_FILES_OK && give(1, r, 0, SIZE, name) == OV_FILES_OK && !strcmp(name, "configx.gpx"));
    assert(put(1, r, SIZE, crc, "\xC3\xA8.gpx", &at) == OV_FILES_OK && give(1, r, 0, SIZE, name) == OV_FILES_OK && !strcmp(name, "route.gpx"));

    /* the link goes twice: each time from where it was */
    assert(put(2, r, SIZE, crc, "a", &at) == OV_FILES_OK && give(2, r, 0, 12345, NULL) == -1);
    ov_files_drop();
    assert(put(3, r, SIZE, crc, "a", &at) == OV_FILES_OK && at == 12345 && give(3, r, at, 30000, NULL) == -1);
    ov_files_drop();
    assert(put(4, r, SIZE, crc, "a", &at) == OV_FILES_OK && at == 30000 && give(4, r, at, SIZE, name) == OV_FILES_OK && same("a.gpx", r, SIZE));
    /* somebody else touched the part file, or it is another route: from the start */
    assert(put(5, r, SIZE, crc, "b", &at) == OV_FILES_OK && give(5, r, 0, 9000, NULL) == -1);
    ov_files_drop();
    save(s_routes, "ble.part", "x", 1);
    assert(put(5, r, SIZE, crc, "b", &at) == OV_FILES_OK && at == 0 && give(5, r, 0, 9000, NULL) == -1);
    ov_files_drop();
    assert(put(5, r, SIZE - 1, ov_files_crc32(0, r, SIZE - 1), "b", &at) == OV_FILES_OK && at == 0 && give(5, r, 0, SIZE - 1, name) == OV_FILES_OK);
    assert(same("b.gpx", r, SIZE - 1));

    /* what is not stored */
    assert(put(6, r, SIZE, crc ^ 1, "bad", &at) == OV_FILES_OK && give(6, r, 0, SIZE, NULL) == OV_FILES_BAD_CRC);
    r[100] = 'x';
    assert(put(6, r, SIZE, ov_files_crc32(0, r, SIZE), "bad", &at) == OV_FILES_OK && at == 0 && give(6, r, 0, SIZE, NULL) == OV_FILES_NOT_GPX);
    r[100] = '<';
    assert(access(s_part, F_OK) != 0 && !same("bad.gpx", r, SIZE));
    assert(put(6, r, 0, 0, "bad", &at) == OV_FILES_NOT_GPX);
    assert(put(6, r, OV_FILES_MAX_ROUTE + 1, 0, "bad", &at) == OV_FILES_TOO_LARGE && !ov_files_active());

    /* a packet is missing: over, and the next time from the last good one */
    assert(put(7, r, SIZE, crc, "c", &at) == OV_FILES_OK && give(7, r, 0, 1000, NULL) == -1);
    uint8_t m[20] = { 0 };
    put32(m, 1016);
    s_nctl = 0;
    ov_files_on_data(m, sizeof m, s_now);
    assert(s_nctl == 1 && s_ctl[0].m[2] == OV_FILES_OUT_OF_STEP && !ov_files_active());
    ov_files_on_data(m, sizeof m, s_now);             /* the rest that was on its way */
    assert(s_nctl == 1);
    assert(put(7, r, SIZE, crc, "c", &at) == OV_FILES_OK && at == 1000);
    cmd(OV_FILES_CANCEL, 8, "", 0);
    assert(s_nctl == 1 && s_ctl[0].m[0] == OV_FILES_CANCEL && !ov_files_active());
    /* more bytes than said */
    uint8_t few[] = "<gpx></gpx>";
    assert(put(9, few, 5, ov_files_crc32(0, few, 5), "d", &at) == OV_FILES_OK);
    ov_files_on_data(m, sizeof m, s_now);
    assert(!ov_files_active());
    /* a ride starts half way: what arrived is kept */
    assert(put(9, r, SIZE, crc, "e", &at) == OV_FILES_OK && give(9, r, 0, 7000, NULL) == -1);
    s_state = OV_FILES_RIDING;
    s_nctl = 0;
    ov_files_step(s_now);
    assert(s_nctl == 1 && s_ctl[0].m[2] == OV_FILES_RIDING);
    s_state = OV_FILES_OK;
    assert(put(9, r, SIZE, crc, "e", &at) == OV_FILES_OK && at == 7000 && give(9, r, at, SIZE, name) == OV_FILES_OK && same("e.gpx", r, SIZE));
    free(r);
}

/* no space: /dev/full refuses every write when the file closes or its buffer is full */
static void full(ov_files_io_t io)
{
    if (access("/dev/full", W_OK) != 0) return;
    uint8_t *r = noise(20000);
    uint32_t at;
    unlink(s_part);
    assert(symlink("/dev/full", s_part) == 0);
    ov_files_init(&io);
    assert(put(1, r, 20000, 1, "f", &at) == OV_FILES_OK && give(1, r, 0, 20000, NULL) == OV_FILES_NO_SPACE && !ov_files_active());
    assert(access(s_part, F_OK) != 0);
    free(r);
}

static void rubbish(void)
{
    static const uint8_t ops[] = { 0, 6, 7, 255 };
    for (int i = 0; i < 4; i++) { cmd(ops[i], 1, "abcdefghijkl", 12); assert(s_nctl == 1 && s_ctl[0].m[2] == OV_FILES_BAD_CMD); }
    cmd(OV_FILES_GET, 1, "abc", 3);  assert(s_ctl[0].m[2] == OV_FILES_BAD_CMD);
    cmd(OV_FILES_GET, 1, "abcd", 4); assert(s_ctl[0].m[2] == OV_FILES_BAD_CMD);
    cmd(OV_FILES_LIST, 1, "a", 1);   assert(s_ctl[0].m[2] == OV_FILES_BAD_CMD);
    for (int i = 0; i < 100000; i++) {
        uint8_t m[256];
        size_t n = (size_t)(rand() % (i % 2 ? 24 : 256));
        for (size_t k = 0; k < n; k++) m[k] = (uint8_t)rand();
        if (n && rand() % 4) m[0] = (uint8_t)(rand() % 7);
        if (n > 9 && m[0] == OV_FILES_PUT) m[4] = m[5] = 0;
        s_nctl = 0;
        s_ngot = 0;
        s_from = 0;
        s_state = rand() % 50 ? OV_FILES_OK : OV_FILES_BUSY;
        if (m[0] == OV_FILES_LIST && n) { if (rand() % 100) continue; ov_files_on_control(m, 2, s_now); ov_files_drop(); }
        else if (rand() % 3) ov_files_on_control(m, n, s_now);
        else ov_files_on_data(m, n, s_now);
        ov_files_step(++s_now);
    }
    ov_files_drop();
}

int main(void)
{
    assert(mkdtemp(s_root));
    snprintf(s_rides, sizeof s_rides, "%s/rides", s_root);
    snprintf(s_routes, sizeof s_routes, "%s/routes", s_root);
    snprintf(s_part, sizeof s_part, "%s/ble.part", s_routes);
    assert(mkdir(s_rides, 0775) == 0);
    assert(ov_files_crc32(0, "123456789", 9) == 0xcbf43926 && ov_files_crc32(ov_files_crc32(0, "1234", 4), "56789", 5) == 0xcbf43926);
    s_got = malloc(200000);
    ov_files_io_t io = { .rides = s_rides, .routes = s_routes, .part = s_part, .state = state, .routes_ready = routes_ready,
                         .control = on_control, .data = on_data, .packet = packet, .fallback = fallback };
    ov_files_init(&io);
    uint8_t *ride = noise(RIDE_SIZE);
    rides(ride);
    routes();
    full(io);
    rubbish();
    free(ride);
    free(s_got);
    char rm[64];
    snprintf(rm, sizeof rm, "rm -r %s", s_root);
    assert(system(rm) == 0);
    puts("test_ov_files: ok");
}
