/* openvelo: the cars behind, on the right edge of the ride pages. SPDX-License-Identifier: GPL-3.0-or-later
 * A thin green line: the radar works and sees no car. A bar with a dot for each car: the top is the rider, a dot goes up as
 * the car comes near; amber, or red for a fast one. A red "!": the radar was heard and gives no data now. */
#pragma once
#include <stdbool.h>

#define OV_RADARBAR_MS 200                    /* how often to call the tick */

/* ride: a ride is on (tones); show: a data page is in front; front: nothing that must stay above the bar is open */
void ov_radarbar_tick(bool ride, bool show, bool front);
/* title of the warning while there are no data from a radar that was heard, NULL = no warning */
const char *ov_radarbar_warning(void);

bool ov_radarbar_sound(void);                 /* default on; follows "Suoni degli avvisi" too */
bool ov_radarbar_set_sound(bool on);          /* false: not saved, nothing changed */
