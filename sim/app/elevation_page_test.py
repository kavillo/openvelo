#!/usr/bin/env python3
"""Puts the elevation cell on a page of the ride in the firmware simulator, rides over hills and checks its views.

    make elevation-page-test      (builds build/appsim first; not part of `make check`)

No maps needed. The cases run at the same time. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import re
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import editor_page_test as e
import graph_page_test as gp
import guide_shots as g
import phone_page_test as p
import turn_page_test as t

ELEVATION = gp.row_of("FIELD_ELEVATION", "k_g_climb")
TOP, FOOT = 226, 290                                   # rows of the drawing: the cell is the last two rows of the page


class Sim(p.Sim):
    def __init__(self, route=True, elevations=True, card=None):
        self.tmp = card or tempfile.TemporaryDirectory()
        d = os.path.join(self.tmp.name, "openvelo")
        track, ele = (os.path.join(self.tmp.name, n) for n in ("track.txt", "track.ele"))
        if not card:
            os.makedirs(os.path.join(d, "routes"))
            with open(os.path.join(d, "LAYOUT"), "w") as f:
                f.write("openvelo-layout 1\n")
            short = os.path.join(self.tmp.name, "short.txt")
            with open(short, "w") as f:
                f.write("45.694 9.66\n45.6945 9.66\n")
            g.subprocess.run([sys.executable, "-B", os.path.join(g.ROOT, "sim/app/hills.py"), short, track, os.path.join(d, "routes/hills.gpx"), ele], check=True)
            if not elevations:
                with open(os.path.join(d, "routes/hills.gpx")) as f:
                    text = f.read()
                with open(os.path.join(d, "routes/hills.gpx"), "w") as f:
                    f.write(re.sub("<ele>.*?</ele>", "", text))
        self.p = g.subprocess.Popen([os.path.join(g.APP, "sim_app"), self.tmp.name, track], stdin=g.subprocess.PIPE,
                                    stdout=g.subprocess.PIPE, stderr=g.subprocess.DEVNULL, cwd=g.ROOT,
                                    env=dict(os.environ, OV_SIM_ROUTE="hills.gpx" if route else "none.gpx", OV_SIM_ELE=ele))
        self.cmd("v 0")


def filled(raw):                                       # the columns with something in them, at the foot of the drawing
    return [g.px(raw, x, FOOT) != g.px(raw, 3, FOOT) for x in range(12, 228, 2)]


def colours(raw): return [g.px(raw, x, FOOT) for x in range(12, 228, 2)]
def coloured(raw): return sum(1 for r, gr, b in colours(raw) if abs(2 * r - gr) > 14 or abs(2 * b - gr) > 14)


def dot(raw):                                          # the x of the rider: the column with the most of the text colour
    n = [sum(1 for y in range(TOP, FOOT + 1) if g.px(raw, x, y) == INK) for x in range(8, 234)]
    return 8 + n.index(max(n))


INK = (2, 6, 3)                                        # the text of the theme day


def caption(raw): return tuple(g.px(raw, x, y) for y in range(206, 219) for x in range(110, 236))


def page(s):                                           # the cell in place of four values of the first page
    gp.add(s, e.CLIMB, ELEVATION)


def recording(raw):                                    # its red mark, after the clock (which is not always as wide)
    return any(c[0] > 20 and c[1] < 25 and c[2] < 12 for c in (g.px(raw, x, 14) for x in range(38, 70)))


def go(s, kmh, climbs=True):
    s.cmd("k 2 0")                                     # the ride starts, the menus close
    s.cmd("v %d" % kmh)
    s.until("the ride", recording, 200)
    if climbs:                                         # the climb page opened by itself: on to the first page
        s.wait(20)
        s.drag(200, 60, 40, 60)
    s.until("the drawing", lambda r: any(filled(r)) and caption(r).count(INK) > 15, 200)


def tap(s, what, test):
    old = caption(s.step())
    s.press(120, 250)
    s.until(what, lambda r: caption(r) != old and test(r), 60)


def free(s):                                           # without a route: the ride so far
    page(s)
    go(s, 100, climbs=False)
    s.until("a tenth of the first km", lambda r: 10 <= sum(filled(r)) < 60, 200)
    s.shot_to("start")
    assert dot(s.step()) > 25, "the dot is not at the end"
    s.until("the whole width", lambda r: all(filled(r)), 900)
    s.wait(60)
    s.shot_to("all")
    r = s.step()
    assert not coloured(r) and dot(r) >= 224, "all of the ride: grey, the dot on the right"
    tap(s, "5 km: part of the width, coloured", lambda r: 10 < sum(filled(r)) < 100 and coloured(r) > 5)
    s.shot_to("5km")
    tap(s, "1 km: all the width", lambda r: all(filled(r)) and coloured(r) > 20)
    s.shot_to("1km")
    tap(s, "all again", lambda r: all(filled(r)) and not coloured(r))


def route(s):                                          # the whole route, then the road ahead
    page(s)
    go(s, 60)
    s.until("the whole route", lambda r: all(filled(r)) and coloured(r), 200)
    s.shot_to("all")
    assert dot(s.step()) < 24, "the dot is not at the start"
    tap(s, "the next 5 km", lambda r: all(filled(r)) and coloured(r) > 20)
    s.shot_to("5km")
    tap(s, "the next km", lambda r: all(filled(r)))
    s.until("the dot stays near the left edge, the road moves", lambda r: 28 <= dot(r) <= 36, 400)
    s.shot_to("1km")
    a = colours(s.step())
    s.until("the road moved", lambda r: colours(r) != a and 28 <= dot(r) <= 36, 200)
    s.cmd("k 2 0")                                     # pause: the menu covers the page
    s.until("the menu of the pause", lambda r: e.blue(r, 20, 60, 262, 304) > 0.8)


def swipe(s):                                          # a swipe that starts on the cell changes the page, not the view; a drag down does nothing
    page(s)
    go(s, 30)
    s.until("the whole route", lambda r: all(filled(r)) and coloured(r), 200)
    a = caption(s.step())
    for y in (255, 285):                               # shorter and longer than a swipe
        s.drag(120, 230, 120, y)
        assert caption(s.step()) == a, "a drag of %d changed the view" % (y - 230)
    s.drag(200, 250, 40, 250)
    s.until("another page", lambda r: caption(r) != a)
    s.drag(40, 250, 200, 250)
    s.until("the same view", lambda r: caption(r) == a)


def bare(s):                                           # a route without elevations: the ride so far
    page(s)
    go(s, 100, climbs=False)
    s.until("the ride so far", lambda r: 10 <= sum(filled(r)) < 60 and dot(r) > 25, 200)
    s.shot_to("all")


def kept(s):                                           # the view is remembered after power off
    page(s)
    go(s, 60)
    s.until("the whole route", lambda r: all(filled(r)) and coloured(r), 200)
    tap(s, "the next 5 km", lambda r: all(filled(r)))
    want = caption(s.step())
    s.wait(80)                                         # the page is saved some seconds after the change
    s.p.kill()
    s.p.wait()
    again = Sim(card=s.tmp)
    try:
        again.wait(60)                                 # boot screen
        go(again, 60)
        again.until("the next 5 km after a new start", lambda r: caption(r) == want, 200)
    finally:
        s.p = again.p


def run(case, bad):
    s = Sim(route=case is not free, elevations=case is not bare)
    s.shot_to = lambda name: (s.wait(3), g.png(s.step(), os.path.join(g.APP, "elevation_page_%s_%s.png" % (case.__name__, name))))
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as x:
        g.png(s.step(), os.path.join(g.APP, "elevation_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/elevation_page_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (free, route, swipe, bare, kept)], bad)
    sys.exit("\n".join(bad) if bad else 0)
