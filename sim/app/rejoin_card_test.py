#!/usr/bin/env python3
"""The yellow card of the way back to the route, and the two settings that switch the cards off, in the firmware simulator.

    make rejoin-card-test    (builds build/appsim first; not part of `make check`)

The rider goes straight on where the route turns right, on a made-up road network. No maps and no network needed.
Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guide_shots as g
import turn_page_test as t

LON = 9.6600
NODES = ((45.6967, 9.66385), (45.6994, 9.66385)) + tuple((45.6927 + 0.0005 * i, LON) for i in range(28))   # a point every 55 m, as a real road has
ROADS = (tuple(range(2, 30)), (10, 0, 1))              # straight on to the north; the one of the route, from 45.6967


def amber(raw, x0, x1):                                # how much of the band under the status bar
    n = [(lambda c: c[0] > 22 and 30 < c[1] < 56 and c[2] < 10)(g.px(raw, x, y)) for y in range(38, 80, 3) for x in range(x0, x1, 3)]
    return sum(n) / len(n)


def yellow(raw): return amber(raw, 14, 52) > 0.4 and amber(raw, 64, 220) < 0.3   # the card: only the square of the arrow is amber
def strip(raw): return amber(raw, 64, 220) > 0.5       # "Off route": all of it


class Sim(t.Sim):
    def __init__(self, directions=b"2"):
        super().__init__(directions)
        self.p.stdin.close()                           # started again with the roads and with a rider who does not turn
        self.p.wait()
        osm, maps = os.path.join(self.tmp.name, "r.osm"), os.path.join(self.tmp.name, "openvelo/maps")
        os.makedirs(maps, exist_ok=True)
        with open(osm, "w") as f:
            f.write("<osm>%s%s</osm>" % (
                "".join('<node id="%d" lat="%f" lon="%f"/>' % (i, *n) for i, n in enumerate(NODES)),
                "".join('<way id="%d">%s<tag k="highway" v="residential"/></way>' % (90 + i, "".join('<nd ref="%d"/>' % n for n in w))
                        for i, w in enumerate(ROADS))))
        subprocess.run([sys.executable, "-B", "-I", os.path.join(g.ROOT, "tools/gen_roads.py"), osm, os.path.join(maps, "r.ovroads")],
                       check=True, stdout=subprocess.DEVNULL)
        track = os.path.join(self.tmp.name, "track.txt")
        with open(track, "w") as f:
            f.write("45.694000 %f\n45.706000 %f\n" % (LON, LON))
        with open(self.log, "w") as log:
            self.p = subprocess.Popen([os.path.join(g.APP, "sim_app"), self.tmp.name, track], stdin=subprocess.PIPE,
                                      stdout=subprocess.PIPE, stderr=log, cwd=g.ROOT, env=dict(os.environ, OV_SIM_ROUTE="bends.gpx"))
        self.cmd("v 0")


def ride(s):
    s.cmd("t 1")
    s.wait(50)
    s.english()
    for _ in range(2):
        s.tap(120, 282)
    s.key(2)
    s.cmd("r")
    s.cmd("v 40")


def on(s):                                             # as before: the card, and no strip under it
    ride(s)
    s.until("the yellow card", yellow, 700)
    s.shot_to("card")
    t.never(s, "the strip with the card", strip, 150)


def hidden(s, name):                                   # no card; "Off route" says it instead
    def told(r):
        if yellow(r):
            raise AssertionError("the yellow card, switched off")
        return strip(r)
    s.until("the strip Off route", told, 800)
    s.shot_to(name)
    t.never(s, "the yellow card, switched off", yellow, 100)


def off_activity(s):                                   # Settings > Activities > the activity > Turn cards
    t.switch_off(s, t.CARDS)
    hidden(s, "strip")


def off_directions(s):                                 # Settings > Map > Directions
    ride(s)
    hidden(s, "strip")


def run(case, bad):
    s = Sim(b"0" if case is off_directions else b"2")
    s.shot_to = lambda name: g.png(s.step(), os.path.join(g.APP, "rejoin_card_%s_%s.png" % (case.__name__, name)))
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as x:
        g.png(s.step(), os.path.join(g.APP, "rejoin_card_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/rejoin_card_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (on, off_activity, off_directions)], bad)
    sys.exit("\n".join(bad) if bad else 0)
