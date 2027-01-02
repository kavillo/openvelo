/* Larger reads from the card. SPDX-License-Identifier: GPL-3.0-or-later
 * stdio reads 128 bytes at a time here, whatever fread() asks for, and the card driver fills PSRAM one sector at a time:
 * the buffer must be internal memory. 4 KB, only while the file is read. */
#pragma once
#include <stdio.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define OV_READBUF_ALLOC(n) heap_caps_malloc((n), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)
#else
#include <stdlib.h>
#define OV_READBUF_ALLOC(n) malloc(n)
#endif
#define OV_READBUF 4096

/* Right after fopen(). Free the result after fclose(); NULL: no memory, the file is read as before. */
static inline void *ov_readbuf(FILE *f)
{
    void *b = OV_READBUF_ALLOC(OV_READBUF);
    if (b) setvbuf(f, (char *)b, _IOFBF, OV_READBUF);
    return b;
}
