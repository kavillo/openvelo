/* openvelo: the Bluetooth service "OpenVelo Files" for the iPhone app: the radio side of ov_files.h. Built with ov_ble.c.
 * Only a phone paired with the code gets in. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifdef OV_BLE
#include <stdbool.h>
#include "host/ble_hs.h"

extern const ble_uuid128_t ov_blefile_service;
extern const struct ble_gatt_chr_def ov_blefile_chars[];
void ov_blefile_init(void);        /* once, before the host starts */
void ov_blefile_unlinked(void);    /* host task: the phone has gone */
bool ov_blefile_busy(void);        /* a transfer is on */
void ov_blefile_live_tick(void);   /* main loop, about once a second: tells the app how the ride goes, if it has asked */
void ov_blefile_hold(bool on);     /* on: ends the transfer, closes its files and refuses new ones; waits for it */
#endif
