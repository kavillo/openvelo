/* openvelo: what the phone app is told about the ride while it goes on: when, and the bytes. No drivers here (live-test).
 * The messages are in docs/architecture/firmware-architecture.md; the radio is in ov_blefile.c. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OV_LIVE_ASK 7      /* app: 7, its number, seconds between two positions (0: only start, pause and end). Answer: 7, the number, 0 */
#define OV_LIVE_TELL 8     /* GEOID: 8, 0, then the bytes of ov_live_pack() */
#define OV_LIVE_SIZE 40
#define OV_LIVE_PAUSED_S 30   /* paused: seldom, only to say that the link is there */

enum { OV_LIVE_IDLE, OV_LIVE_RIDING, OV_LIVE_PAUSED };

typedef struct {
    uint8_t state;
    uint32_t now, start;       /* UTC, 0 = not known; start is the same number for all of a ride */
    bool pos, has_alt;
    double lat, lon;
    float alt_m, kmh, metres;
    uint32_t moving_s;
    int ascent_m, hr, power, cadence;   /* -1: not known */
} ov_live_t;

void ov_live_pack(uint8_t out[OV_LIVE_SIZE], const ov_live_t *l);

typedef struct { bool on, told; uint8_t every_s, state; uint32_t sent_ms; } ov_live_clock_t;
void ov_live_ask(ov_live_clock_t *c, uint8_t every_s);                        /* the app wants to know, and is told at once */
bool ov_live_due(const ov_live_clock_t *c, uint8_t state, uint32_t now_ms);
void ov_live_sent(ov_live_clock_t *c, uint8_t state, uint32_t now_ms);
