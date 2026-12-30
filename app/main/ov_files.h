/* openvelo: rides to the phone and routes from it over Bluetooth: the messages and the files, without the radio.
 * Pure C with stdio, no ESP code: host-tested (test/app/test_ov_files.c). The radio side is ov_blefile.c.
 * One transfer at a time. Rides are only read; routes only go to `routes`, never over one that is there.
 * Not thread-safe: the caller has the lock. SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Numbers are little-endian. The phone gives every command a tag, repeated in all that answers it.
 *   Control, phone -> device     op, tag, ...
 *     LIST    -                          answer: rides (u16), bytes of the list (u32); then the list on Data
 *     GET     start (u32), name          answer: size (u32), CRC-32 of the whole file (u32); then the file on Data
 *     PUT     size (u32), CRC-32 (u32), name     answer: position to start from (u32); then the phone sends on Data
 *     ACK     position (u32): all bytes before it have arrived; no answer
 *     CANCEL  -                          answer: nothing more
 *   Control, device -> phone     op, tag, result, ...    (ACK: op, tag, position)
 *     DONE    the transfer is over; after a PUT that went well, the file name used
 *   Data, both ways              position (u32), bytes
 * Whoever sends stays at most OV_FILES_WINDOW bytes ahead of the last ACK.
 * One ride in the list: size (u32), length of the name (u8), name. Newest first. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OV_FILES_VER       1
#define OV_FILES_WINDOW    4096
#define OV_FILES_ACK_EVERY 1024          /* the device confirms a route this often; the phone should do the same with a ride */
#define OV_FILES_MAX_ROUTE (4u << 20)    /* as over Wi-Fi */
#define OV_FILES_MAX_LIST  200
#define OV_FILES_MAX_CMD   160
#define OV_FILES_QUIET_MS  15000         /* nothing from the phone for this long: the transfer is over */

enum { OV_FILES_LIST = 1, OV_FILES_GET, OV_FILES_PUT, OV_FILES_ACK, OV_FILES_CANCEL, OV_FILES_DONE };

typedef enum {
    OV_FILES_OK, OV_FILES_RIDING, OV_FILES_BUSY, OV_FILES_NOT_FOUND, OV_FILES_TOO_LARGE, OV_FILES_NO_SPACE,
    OV_FILES_NOT_GPX, OV_FILES_BAD_CRC, OV_FILES_STORAGE, OV_FILES_BAD_CMD, OV_FILES_OUT_OF_STEP, OV_FILES_QUIET,
} ov_files_result_t;

typedef struct {
    const char *rides, *routes, *part;                 /* two folders, and the file a route is written to until it is whole */
    ov_files_result_t (*state)(void);                  /* OK, RIDING or BUSY: asked before and during every transfer */
    bool (*routes_ready)(void);                        /* makes the folder of the routes */
    void (*control)(const uint8_t *msg, size_t len);   /* may wait for room; lost only with the link */
    bool (*data)(const uint8_t *msg, size_t len);      /* false: no room now, asked again */
    size_t (*packet)(void);                            /* largest message now, OV_FILES_PACKET_MAX at most */
    const char *(*fallback)(void);                     /* name of a route whose name has no usable letter */
} ov_files_io_t;
#define OV_FILES_PACKET_MAX 253

void ov_files_init(const ov_files_io_t *io);
void ov_files_on_control(const uint8_t *msg, size_t len, uint32_t now_ms);
void ov_files_on_data(const uint8_t *msg, size_t len, uint32_t now_ms);
/* Does the next bit of work. True: call it again at once; false: nothing to do until the phone says something or for a moment. */
bool ov_files_step(uint32_t now_ms);
/* The link is gone, or the card is about to go: closes the files. What arrived of a route is kept and goes on with the next PUT
 * of the same route, until the restart. */
void ov_files_drop(void);
bool ov_files_active(void);
/* true once for every route stored */
bool ov_files_take_route(char *name, size_t size);
uint32_t ov_files_crc32(uint32_t crc, const void *data, size_t len);   /* start with 0; the usual CRC-32 (zip, PNG) */
