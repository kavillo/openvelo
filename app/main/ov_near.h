/* Latitude to zoom 20 pixels and back, for a row of points near each other. SPDX-License-Identifier: GPL-3.0-or-later
 * The ESP32-S3 works out double in software, and a sine and a logarithm for each of thousands of points take seconds.
 * Here they are done once, and again only where the points go too far from that place: in between, a series around it.
 * The error is far below a pixel (0.1 m). Start with a struct of zeros. */
#pragma once
#include <math.h>
#include <stdbool.h>

#define OV_NEAR_PX   268435456.0             /* the world at zoom 20: 256 << 20 pixels */
#define OV_NEAR_PI   3.14159265358979323846
#define OV_NEAR_DEG  0.02                    /* about 2 km */
#define OV_NEAR_STEP 14000.0                 /* pixels, about the same */

typedef struct { bool on; double lat, y, k1; float k2, k3; } ov_near_t;

static inline double ov_near_lat_to_py(ov_near_t *n, double lat)
{
    double d = lat - n->lat;
    if (!n->on || !(d < OV_NEAR_DEG && d > -OV_NEAR_DEG)) {
        const double r = OV_NEAR_PI / 180, s = sin(lat * r), c2 = 1 - s * s, c = sqrt(c2), k = OV_NEAR_PX / (2 * OV_NEAR_PI);
        n->lat = lat;
        n->y = (0.5 - log((1 + s) / (1 - s)) / (4 * OV_NEAR_PI)) * OV_NEAR_PX;
        n->k1 = k * r / c;
        n->k2 = (float)(k * r * r * s / (2 * c2));
        n->k3 = (float)(k * r * r * r * (1 + s * s) / (6 * c2 * c));
        n->on = c > 0.2;                     /* next to the poles the series is not good enough */
        return n->y;
    }
    const float f = (float)d;
    return n->y - (d * n->k1 + (double)(f * f * (n->k2 + f * n->k3)));
}

/* degrees */
static inline double ov_near_py_to_lat(ov_near_t *n, double py)
{
    double d = n->y - py;
    if (!n->on || !(d < OV_NEAR_STEP && d > -OV_NEAR_STEP)) {
        const double lat = atan(sinh(OV_NEAR_PI * (1 - 2 * (py / OV_NEAR_PX)))), s = sin(lat), c = cos(lat);
        const double u = 2 * OV_NEAR_PI / OV_NEAR_PX, deg = 180 / OV_NEAR_PI;
        n->y = py;
        n->lat = lat * deg;
        n->k1 = c * u * deg;
        n->k2 = (float)(-s * c * u * u * deg / 2);
        n->k3 = (float)(-c * (c * c - s * s) * u * u * u * deg / 6);
        n->on = true;
        return n->lat;
    }
    const float f = (float)d;
    return n->lat + (d * n->k1 + (double)(f * f * (n->k2 + f * n->k3)));
}
