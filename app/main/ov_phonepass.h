/* openvelo: the password of our own network for the phone (ov_upload.h). SPDX-License-Identifier: GPL-3.0-or-later
 * New at every start, unless the rider wants a fixed one: that is made once, on the device, and kept as plain text in
 * openvelo/config/phonepass. Only for the screen task. */
#pragma once
#include <stdbool.h>

#define OV_PHONEPASS_LEN 10          /* of the fixed one: it stays in use, so it is longer than the 8 digits of the others */

bool ov_phonepass_fixed(void);
/* On makes a new password: off and on again changes it. false: not saved, nothing has changed. */
bool ov_phonepass_set_fixed(bool on);
/* the password for a start of the network: the fixed one, or 8 new digits */
void ov_phonepass_get(char out[OV_PHONEPASS_LEN + 1]);
