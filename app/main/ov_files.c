/* openvelo: see ov_files.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ov_files.h"
#include "ov_recover.h"
#include "ov_upload_name.h"

#define FILE_BUF 4096
#define PATH_LEN 128

typedef enum { IDLE, SENDING, RECEIVING } way_t;
static ov_files_io_t s_io;
static struct {
    way_t mode;
    uint8_t tag;
    uint32_t total, pos, acked, heard_ms;
    FILE *f;              /* the ride, or the route being written */
    uint8_t *list;        /* what LIST sends, instead of a file */
    char base[OV_ROUTE_BASE_MAX];
} s;
/* what is in the part file: kept when the link goes */
static struct { bool ok; uint32_t size, crc, pos, run; } s_part;
static char s_route[OV_ROUTE_FILE_MAX];
static bool s_route_new;

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

uint32_t ov_files_crc32(uint32_t crc, const void *data, size_t len)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
    };
    const uint8_t *p = data;
    crc = ~crc;
    while (len--) {
        crc ^= *p++;
        crc = crc >> 4 ^ t[crc & 15];
        crc = crc >> 4 ^ t[crc & 15];
    }
    return ~crc;
}

void ov_files_init(const ov_files_io_t *io) { s_io = *io; }
bool ov_files_active(void) { return s.mode != IDLE; }

static void answer(uint8_t op, uint8_t tag, ov_files_result_t r, const void *more, size_t n)
{
    uint8_t m[3 + 8 + OV_ROUTE_FILE_MAX] = { op, tag, (uint8_t)r };
    if (n) memcpy(m + 3, more, n);
    s_io.control(m, 3 + n);
}

static void part_forget(void)
{
    s_part.ok = false;
    unlink(s_io.part);
}

static bool close_file(void)
{
    bool ok = !s.f || fclose(s.f) == 0;
    s.f = NULL;
    return ok;
}

void ov_files_drop(void)
{
    if (!close_file() && s.mode == RECEIVING) part_forget();
    free(s.list);
    s.list = NULL;
    s.mode = IDLE;
}

static void done(ov_files_result_t r, const char *name)
{
    uint8_t tag = s.tag;
    ov_files_drop();
    answer(OV_FILES_DONE, tag, r, name, name ? strlen(name) : 0);
}

static void begin(way_t mode, uint8_t tag, uint32_t total, uint32_t pos, uint32_t now)
{
    s.mode = mode;
    s.tag = tag;
    s.total = total;
    s.pos = s.acked = pos;
    s.heard_ms = now;
}

/* ---- rides ---- */

static bool ride_path(const char *name, char *path)   /* false: no such ride, or it is being written */
{
    return ov_ride_file_ok(name) && snprintf(path, PATH_LEN, "%s/%s", s_io.rides, name) < PATH_LEN && !ov_recover_is_open(path);
}

static void on_list(uint8_t tag, uint32_t now)
{
    char (*names)[OV_RIDE_NAME_LEN] = malloc(OV_FILES_MAX_LIST * sizeof *names);
    uint8_t *list = malloc(OV_FILES_MAX_LIST * (5 + OV_RIDE_NAME_LEN));
    if (!names || !list) {
        free(names);
        free(list);
        answer(OV_FILES_LIST, tag, OV_FILES_STORAGE, NULL, 0);
        return;
    }
    int n = ov_rides_newest(s_io.rides, names, OV_FILES_MAX_LIST);
    uint16_t rides = 0;
    uint32_t len = 0;
    for (int i = 0; i < n; i++) {
        char path[PATH_LEN];
        struct stat st;
        if (!ride_path(names[i], path) || stat(path, &st) != 0) continue;
        size_t l = strlen(names[i]);
        put32(list + len, (uint32_t)st.st_size);
        list[len + 4] = (uint8_t)l;
        memcpy(list + len + 5, names[i], l);
        len += 5 + (uint32_t)l;
        rides++;
    }
    free(names);
    uint8_t m[6] = { (uint8_t)rides, (uint8_t)(rides >> 8) };
    put32(m + 2, len);
    begin(SENDING, tag, len, 0, now);
    s.list = list;
    answer(OV_FILES_LIST, tag, OV_FILES_OK, m, sizeof m);
}

static FILE *buffered(const char *path, const char *how)
{
    FILE *f = fopen(path, how);
    if (f) setvbuf(f, NULL, _IOFBF, FILE_BUF);
    return f;
}

static ov_files_result_t open_ride(const char *name, uint32_t start, uint32_t *size, uint32_t *crc)
{
    char path[PATH_LEN];
    if (!ride_path(name, path) || !(s.f = buffered(path, "rb"))) return OV_FILES_NOT_FOUND;
    uint8_t buf[256];
    size_t n;
    *size = *crc = 0;
    while ((n = fread(buf, 1, sizeof buf, s.f)) > 0) {
        *crc = ov_files_crc32(*crc, buf, n);
        *size += (uint32_t)n;
    }
    bool ok = !ferror(s.f);
    if (ok && start > *size) { close_file(); return OV_FILES_BAD_CMD; }
    if (ok && fseek(s.f, (long)start, SEEK_SET) == 0) return OV_FILES_OK;
    close_file();
    return OV_FILES_STORAGE;
}

static void on_get(uint8_t tag, const uint8_t *arg, const char *name, uint32_t now)
{
    uint32_t start = get32(arg), size, crc;
    ov_files_result_t r = open_ride(name, start, &size, &crc);
    if (r != OV_FILES_OK) { answer(OV_FILES_GET, tag, r, NULL, 0); return; }
    uint8_t m[8];
    put32(m, size);
    put32(m + 4, crc);
    begin(SENDING, tag, size, start, now);
    answer(OV_FILES_GET, tag, OV_FILES_OK, m, sizeof m);
}

static bool send_some(void)
{
    if (s.pos == s.total) {
        if (s.acked == s.total) { done(OV_FILES_OK, NULL); return true; }
        return false;
    }
    uint8_t m[OV_FILES_PACKET_MAX];
    size_t n = s_io.packet();
    if (n > sizeof m) n = sizeof m;
    if (n <= 4) return false;
    n -= 4;
    if (n > s.total - s.pos) n = s.total - s.pos;
    if (s.pos + n - s.acked > OV_FILES_WINDOW) return false;
    put32(m, s.pos);
    if (s.list) memcpy(m + 4, s.list + s.pos, n);
    else if (fread(m + 4, 1, n, s.f) != n) { done(OV_FILES_STORAGE, NULL); return true; }
    if (!s_io.data(m, 4 + n)) {
        if (s.f && fseek(s.f, (long)s.pos, SEEK_SET) != 0) { done(OV_FILES_STORAGE, NULL); return true; }
        return false;
    }
    s.pos += (uint32_t)n;
    return true;
}

/* ---- routes ---- */

static ov_files_result_t write_error(void) { return errno == ENOSPC ? OV_FILES_NO_SPACE : OV_FILES_STORAGE; }

/* The part file goes on only when it is of the same route and has all the bytes counted */
static bool part_open(uint32_t size, uint32_t crc)
{
    struct stat st;
    if (s_part.ok && s_part.size == size && s_part.crc == crc && stat(s_io.part, &st) == 0 && (uint32_t)st.st_size == s_part.pos &&
        (s.f = buffered(s_io.part, "ab"))) return true;
    s_part.ok = false;
    if (!(s.f = buffered(s_io.part, "wb"))) return false;
    s_part.ok = true;
    s_part.size = size;
    s_part.crc = crc;
    s_part.pos = s_part.run = 0;
    return true;
}

static void on_put(uint8_t tag, const uint8_t *arg, const char *name, uint32_t now)
{
    uint32_t size = get32(arg), crc = get32(arg + 4);
    ov_files_result_t r = !size ? OV_FILES_NOT_GPX : size > OV_FILES_MAX_ROUTE ? OV_FILES_TOO_LARGE
                          : !s_io.routes_ready() || !part_open(size, crc) ? OV_FILES_STORAGE : OV_FILES_OK;
    if (r != OV_FILES_OK) { answer(OV_FILES_PUT, tag, r, NULL, 0); return; }
    ov_upload_name(name, s.base, sizeof s.base, s_io.fallback());
    uint8_t m[4];
    put32(m, s_part.pos);
    begin(RECEIVING, tag, size, s_part.pos, now);
    answer(OV_FILES_PUT, tag, OV_FILES_OK, m, sizeof m);
}

static void ack(void)
{
    uint8_t m[6] = { OV_FILES_ACK, s.tag };
    put32(m + 2, s.pos);
    s.acked = s.pos;
    s_io.control(m, sizeof m);
}

void ov_files_on_data(const uint8_t *msg, size_t len, uint32_t now)
{
    if (s.mode != RECEIVING || len <= 4) return;   /* what was on its way when the transfer ended */
    size_t n = len - 4;
    if (get32(msg) != s.pos || n > s.total - s.pos) { done(OV_FILES_OUT_OF_STEP, NULL); return; }
    s.heard_ms = now;
    errno = 0;
    if (fwrite(msg + 4, 1, n, s.f) != n) {
        ov_files_result_t r = write_error();
        close_file();
        part_forget();
        done(r, NULL);
        return;
    }
    s_part.run = ov_files_crc32(s_part.run, msg + 4, n);
    s.pos += (uint32_t)n;
    s_part.pos = s.pos;
    if (s.pos - s.acked >= OV_FILES_ACK_EVERY && s.pos < s.total) ack();
}

static bool is_gpx(void)
{
    char buf[2049];
    FILE *f = fopen(s_io.part, "rb");
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    if (f) fclose(f);
    buf[n] = 0;
    return strstr(buf, "<gpx") != NULL;
}

/* every byte is here: checks the route and gives it its name */
static void store(void)
{
    ack();
    errno = 0;
    ov_files_result_t r = close_file() ? OV_FILES_OK : write_error();
    if (r == OV_FILES_OK && s_part.run != s_part.crc) r = OV_FILES_BAD_CRC;
    if (r == OV_FILES_OK && !is_gpx()) r = OV_FILES_NOT_GPX;
    if (r == OV_FILES_OK && !ov_route_keep(s_io.part, s_io.routes, s.base, s_route, sizeof s_route)) r = OV_FILES_STORAGE;
    if (r != OV_FILES_OK) { part_forget(); done(r, NULL); return; }
    s_part.ok = false;
    s_route_new = true;
    done(OV_FILES_OK, s_route);
}

bool ov_files_take_route(char *name, size_t size)
{
    if (!s_route_new) return false;
    s_route_new = false;
    snprintf(name, size, "%s", s_route);
    return true;
}

/* ---- both ---- */

void ov_files_on_control(const uint8_t *msg, size_t len, uint32_t now)
{
    if (len < 2 || len > OV_FILES_MAX_CMD) return;
    uint8_t op = msg[0], tag = msg[1];
    if (op == OV_FILES_ACK) {
        if (len != 6 || s.mode != SENDING || tag != s.tag) return;
        uint32_t at = get32(msg + 2);
        if (at < s.acked || at > s.pos) return;
        s.acked = at;
        s.heard_ms = now;
        return;
    }
    if (op == OV_FILES_CANCEL) {
        ov_files_drop();
        answer(op, tag, OV_FILES_OK, NULL, 0);
        return;
    }
    size_t head = op == OV_FILES_LIST ? 2 : op == OV_FILES_GET ? 6 : op == OV_FILES_PUT ? 10 : 0;
    if (!head || (op == OV_FILES_LIST ? len != head : len <= head)) { answer(op, tag, OV_FILES_BAD_CMD, NULL, 0); return; }
    ov_files_result_t r = s.mode != IDLE ? OV_FILES_BUSY : s_io.state();
    if (r != OV_FILES_OK) { answer(op, tag, r, NULL, 0); return; }
    char name[OV_FILES_MAX_CMD];
    memcpy(name, msg + head, len - head);
    name[len - head] = 0;
    if (op == OV_FILES_LIST) on_list(tag, now);
    else if (op == OV_FILES_GET) on_get(tag, msg + 2, name, now);
    else on_put(tag, msg + 2, name, now);
}

bool ov_files_step(uint32_t now)
{
    if (s.mode == IDLE) return false;
    ov_files_result_t r = s_io.state();
    if (r == OV_FILES_OK && now - s.heard_ms > OV_FILES_QUIET_MS) r = OV_FILES_QUIET;
    if (r != OV_FILES_OK) { done(r, NULL); return false; }
    if (s.mode == SENDING) return send_some();
    if (s.pos == s.total) store();
    return false;
}
