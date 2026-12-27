/* Host test of app/main/ov_sensfind.c: sensors of a kind take turns, and which activities were found.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_sensfind.h"

#define SH 34
#define HR 120

int main(void)
{
    uint8_t a[OV_FIND_MAX];
    /* 0, 1: the shifters of two bikes, activities 1 and 2; 2: a strap with none; 3: a third shifter with none */
    ov_find_sensor_t s[] = { { SH, 101, 1 }, { SH, 202, 2 }, { HR, 7, -1 }, { SH, 303, -1 } };

    /* one of a kind: ant.c looks for it. Only a channel left over from a pair needs help */
    ov_find_ch_t ch = { .num = 7, .for_ms = 60000 };
    assert(ov_find_next(s, 3, HR, &ch, false) == -1);
    ch.failed = true;
    assert(ov_find_next(s, 3, HR, &ch, false) == 2);

    /* two of a kind, no wait running (it is off): turns, and the one that answers stays */
    ch = (ov_find_ch_t){ .num = 101, .for_ms = 5000 };
    assert(ov_find_next(s, 3, SH, &ch, false) == -1);          /* searching */
    ch.failed = true;
    assert(ov_find_next(s, 3, SH, &ch, false) == 1);
    ch.num = 202;
    assert(ov_find_next(s, 3, SH, &ch, false) == 0);
    ch = (ov_find_ch_t){ .num = 202, .live = true, .heard = true, .for_ms = 60000 };
    assert(ov_find_next(s, 3, SH, &ch, false) == -1);
    ch = (ov_find_ch_t){ .num = 202, .for_ms = 16000 };        /* the nRF said nothing: do not wait for ever */
    assert(ov_find_next(s, 3, SH, &ch, false) == 0);
    ch.num = 999;                                              /* the sensor of the channel was removed */
    assert(ov_find_next(s, 3, SH, &ch, false) == 0);
    /* a ride: a sensor that was lost is looked for again, not the one of the other bike */
    ch = (ov_find_ch_t){ .num = 202, .heard = true, .failed = true };
    assert(ov_find_next(s, 3, SH, &ch, true) == 1);
    assert(ov_find_next(s, 3, SH, &ch, false) == 0);

    /* the wait: 8 s to 30 s after power on. The time is shared */
    ov_find_open(8000, 30000);
    assert(ov_find_slot_s(s, 3, SH, 8000) == 10);              /* 11 each, at most 10 */
    assert(ov_find_slot_s(s, 4, SH, 8000) == 7);
    ov_find_tried(SH, 101);
    assert(ov_find_slot_s(s, 3, SH, 27000) == 5);              /* never less than 5 */
    assert(!ov_find_over(s, 3, 8000) && ov_find_over(s, 3, 30000));
    /* the first bike answers: after two seconds the other one has its turn, once */
    ov_find_saw(SH, 101);
    ch = (ov_find_ch_t){ .num = 101, .live = true, .heard = true, .for_ms = 1000 };
    assert(ov_find_next(s, 3, SH, &ch, false) == -1);
    ch.for_ms = 2000;
    assert(ov_find_next(s, 3, SH, &ch, true) == -1);           /* not in a ride */
    assert(ov_find_next(s, 3, SH, &ch, false) == 1);
    ov_find_tried(SH, 202);
    assert(ov_find_next(s, 3, SH, &ch, false) == -1);
    assert(ov_find_next(s, 4, SH, &ch, false) == -1);          /* a sensor without activity is not worth a gap */
    assert(!ov_find_over(s, 3, 20000));
    assert(ov_find_acts(s, 3, a) == 1 && a[0] == 1);
    /* the other one is not there, the wait is over: the first one gets the channel back, before the third */
    ov_find_close();
    ch = (ov_find_ch_t){ .num = 202, .failed = true };
    assert(ov_find_next(s, 4, SH, &ch, false) == 0);
    /* and from then on all take turns, also the third */
    assert(ov_find_next(s, 4, SH, &ch, false) == 3);
    ch.num = 303;
    assert(ov_find_next(s, 4, SH, &ch, false) == 0);

    /* both found: both activities, and no more waiting */
    ov_find_saw(SH, 202);
    ov_find_saw(HR, 7);
    assert(ov_find_over(s, 3, 20000));
    assert(ov_find_acts(s, 3, a) == 2 && a[0] == 1 && a[1] == 2);
    s[1].act = 1;                                              /* two sensors of the same activity: once */
    assert(ov_find_acts(s, 3, a) == 1);
    s[0].act = s[1].act = -1;                                  /* no activity at all: nothing to say, at the end of the wait */
    assert(ov_find_acts(s, 3, a) == 0 && !ov_find_over(s, 3, 20000));
    puts("PASS: sensors take turns");
    return 0;
}
