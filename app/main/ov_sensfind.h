/* openvelo: which paired sensor to look for next, and which activities the sensors found after power on belong to.
 * The nRF has one channel per kind of sensor, so two paired sensors of one kind (a shifter on each of two bikes) take
 * turns until one answers. While the unit still waits after power on, one that answered makes room for the others that
 * belong to a different activity: both bikes may be there, and then the rider is asked. Pure logic, no hardware:
 * ov_sensrun.c feeds it once a second. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_FIND_MAX 8

typedef struct { uint8_t type; uint16_t num; int act; } ov_find_sensor_t;   /* act: index of its activity, -1 = none */

typedef struct {          /* the channel of one kind of sensor */
    uint16_t num;         /* the sensor it is for */
    bool live;            /* its data arrive now */
    bool failed;          /* the nRF gave up the search */
    bool heard;           /* it has answered since the search began */
    uint32_t for_ms;      /* time since it answered, or since the search began */
} ov_find_ch_t;

void ov_find_open(uint32_t now_ms, uint32_t end_ms);   /* the wait after power on begins */
void ov_find_close(void);                              /* it is over; what was found is kept */
void ov_find_tried(uint8_t type, uint16_t num);
void ov_find_saw(uint8_t type, uint16_t num);
bool ov_find_seen(uint8_t type, uint16_t num);

/* Index in s of the sensor to connect to now, -1 = leave the channel alone. hold: a ride is on, a sensor that was
 * lost is looked for again and not the one of the other bike. */
int ov_find_next(const ov_find_sensor_t *s, int n, uint8_t type, const ov_find_ch_t *ch, bool hold);
/* Seconds to search for each, so that every one has its turn before the wait ends. */
int ov_find_slot_s(const ov_find_sensor_t *s, int n, uint8_t type, uint32_t now_ms);
/* True when there is nothing more to wait for: the time is up, or every sensor with an activity was found. */
bool ov_find_over(const ov_find_sensor_t *s, int n, uint32_t now_ms);
/* The activities of the sensors found, each once, in the order of the activities. Returns how many. */
int ov_find_acts(const ov_find_sensor_t *s, int n, uint8_t acts[OV_FIND_MAX]);
