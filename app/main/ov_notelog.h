/* openvelo: the phone notifications of the last 24 hours, and which apps may show theirs. Pure C, no ESP code: host-tested.
 * Not thread-safe: the caller serialises (the LVGL lock). Times are local seconds, as the phone gives them.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "ov_notify.h"

#define OV_NOTELOG_MAX   50
#define OV_NOTELOG_KEEP  86400
#define OV_NOTELOG_TITLE 112
#define OV_NOTELOG_TEXT  1008
#define OV_NOTELOG_FILE_MAX (16 + OV_NOTELOG_MAX * (13 + 2 * OV_NOTIFY_APP_MAX + OV_NOTELOG_TITLE + OV_NOTELOG_TEXT))

typedef struct {
    uint32_t key;       /* its own number until the restart */
    uint32_t at;
    bool seen;          /* the list was open after it came */
    char app[OV_NOTIFY_APP_MAX], name[OV_NOTIFY_APP_MAX];   /* as in ov_notify_t */
    char title[OV_NOTELOG_TITLE], text[OV_NOTELOG_TEXT];
} ov_note_t;

/* `mem`: OV_NOTELOG_MAX places, kept by this module; NULL: nothing is stored. */
void ov_notelog_init(ov_note_t *mem);
/* Title and text are cleaned here. `at` 0: now. `now` 0: not known. False: too old, already there, or nothing readable. */
bool ov_notelog_add(const ov_notify_t *n, const char *title, const char *text, uint32_t at, uint32_t now);
void ov_notelog_set_name(const char *app, const char *name);
/* Drops what is older than 24 hours. */
void ov_notelog_expire(uint32_t now);
void ov_notelog_clear(void);
void ov_notelog_seen(void);
int ov_notelog_count(void);
int ov_notelog_unseen(void);
const ov_note_t *ov_notelog_get(int i);          /* 0 = the newest; NULL past the end */
const ov_note_t *ov_notelog_find(uint32_t key);
uint32_t ov_notelog_rev(void);                   /* grows at every change */
/* The file. Decoding adds to what is there; false: damaged, nothing taken. */
size_t ov_notelog_encode(uint8_t *out, size_t cap);
bool ov_notelog_decode(const uint8_t *p, size_t len);

/* ---- which apps ---- */
#define OV_NOTEAPPS_MAX 24
#define OV_NOTEAPPS_FILE_MAX (64 + OV_NOTEAPPS_MAX * (2 * OV_NOTIFY_APP_MAX + 8))
typedef struct { char id[OV_NOTIFY_APP_MAX], name[OV_NOTIFY_APP_MAX]; bool on; } ov_noteapp_t;
typedef struct ov_noteapps_s {
    bool chosen_only;   /* false: every app */
    bool calls;         /* with chosen_only: phone calls too */
    int n;
    ov_noteapp_t app[OV_NOTEAPPS_MAX];
} ov_noteapps_t;

/* Every app; ready to choose: WhatsApp on, calls on. */
void ov_noteapps_default(ov_noteapps_t *a);
/* May this one be shown and stored? An app never met before is added to the list, switched off. *changed: to be saved. */
bool ov_noteapps_allow(ov_noteapps_t *a, const char *id, const char *name, bool call, bool *changed);
bool ov_noteapps_set_name(ov_noteapps_t *a, const char *id, const char *name);   /* true: changed */
size_t ov_noteapps_encode(const ov_noteapps_t *a, char *out, size_t cap);        /* text, one line for each */
bool ov_noteapps_decode(ov_noteapps_t *a, const char *text, size_t len);         /* false: not ours, `a` as it was */
