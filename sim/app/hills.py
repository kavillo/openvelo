#!/usr/bin/env python3
# Rolling hills for the simulator: makes a track 20 km long (what is missing goes on across the fields, in wide bends) and writes
# TRACK.txt again as OUT.txt, a route with elevations, and the elevations alone for OV_SIM_ELE.
# usage: hills.py TRACK.txt OUT.txt OUT.gpx OUT.ele    SPDX-License-Identifier: GPL-3.0-or-later
import math, sys

LENGTH = 20000
STEP = 25


def hills(d):                                          # metres above the sea, `d` metres after the start: long hills, short ones on them
    return 160 + 130 * (1 - math.cos(2 * math.pi * d / 9000)) + 25 * (1 - math.cos(2 * math.pi * d / 1900)) + 4 * math.sin(2 * math.pi * d / 520)


def run(a, b):                                         # metres north and east from a to b
    return (b[0] - a[0]) * 111320, (b[1] - a[1]) * 111320 * math.cos(math.radians(a[0]))


def longer(pts):
    cum = [0.0]
    for a, b in zip(pts, pts[1:]):
        cum.append(cum[-1] + math.hypot(*run(a, b)))
    north, east = run(pts[-2], pts[-1])
    way = math.atan2(east, north)
    done = 0.0
    while cum[-1] < LENGTH:
        done += STEP
        turn = way + math.radians(70) * math.sin(2 * math.pi * done / 7000)
        la, lo = pts[-1]
        pts.append((round(la + STEP * math.cos(turn) / 111320, 6), round(lo + STEP * math.sin(turn) / 111320 / math.cos(math.radians(la)), 6)))
        cum.append(cum[-1] + STEP)
    return pts, cum


if __name__ == "__main__":
    with open(sys.argv[1]) as f:
        pts, cum = longer([tuple(map(float, l.split())) for l in f if l.strip()])
    ele = [hills(d) for d in cum]
    with open(sys.argv[2], "w") as f:
        f.write("".join("%f %f\n" % p for p in pts))
    with open(sys.argv[3], "w") as f:
        f.write('<?xml version="1.0"?><gpx version="1.1"><trk><name>Hills</name><trkseg>\n')
        for (la, lo), e in zip(pts, ele):
            f.write('<trkpt lat="%f" lon="%f"><ele>%.1f</ele></trkpt>\n' % (la, lo, e))
        f.write('</trkseg></trk></gpx>\n')
    with open(sys.argv[4], "w") as f:
        f.write("".join("%.1f\n" % e for e in ele))
