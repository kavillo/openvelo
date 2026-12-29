#!/usr/bin/env python3
"""Home: the activity in use all over the screen, the long press that opens the list of the activities, and that nothing else
changes the activity, in the firmware simulator.

    make home-page-test       (builds build/appsim first; not part of `make check`)

A ride used to go on as the first activity when it was resumed with a touch on "You are moving": the hidden row of cards on
Home took a scroll made by the program for one by the rider. No maps and no network needed. Standard library only.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import elev_page_test as elev
import guide_shots as g
import newver_page_test as v
import phone_page_test as p
from sensors_page_test import shot

BLUE, ORANGE, GREEN, YELLOW = (3, 23, 27), (23, 20, 3), (3, 31, 8), (28, 47, 3)   # 5-6-5 bits: road, gravel, MTB, trekking
CARD_Y = {"road": 95, "gravel": 155, "mtb": 215, "trekking": 275}


def ink(raw, x0, x1): return sum(1 for y in range(38, 58) for x in range(x0, x1) if g.px(raw, x, y)[1] < 45)   # in the title
def near(c, d): return abs(c[0] - d[0]) <= 1 and abs(c[1] - d[1]) <= 2 and abs(c[2] - d[2]) <= 1
def home(raw, d): return all(near(g.px(raw, x, y), d) for x, y in ((200, 100), (230, 100), (230, 240), (230, 2), (200, 317))) and shaded(raw)   # the bar too
def shaded(raw): return all(sum(g.px(raw, 4, y)) > sum(g.px(raw, 200, y)) + 5 for y in (2, 100, 317))   # lighter on the left


def used(s):                                           # the activity in use, from its state on the card (two copies, the last written)
    f = max(glob.glob(os.path.join(s.tmp.name, "openvelo/config/activity-?.bin")), key=lambda p: os.stat(p).st_mtime_ns)
    d = open(f, "rb").read()
    return next(n for n in ("road", "gravel", "mtb", "trekking") if n.encode() in d)


def want(s, name, colour=None):
    if used(s) != name:
        raise AssertionError("in use: %s, not %s" % (used(s), name))
    if colour:
        s.until("Home of " + name, lambda r: home(r, colour))


def hold(s, x=120, y=160):
    s.step(["p %d %d 1" % (x, y)])
    s.wait(7)
    s.step(["p %d %d 0" % (x, y)])
    s.wait(10)


def pick(s, name):
    hold(s)
    s.tap(120, CARD_Y[name])


def choose(s):
    s.home()
    s.until("Home of road", lambda r: home(r, BLUE))
    shot(s, "1 road")
    hold(s)
    raw = s.step()
    if home(raw, BLUE) or not near(g.px(raw, 200, CARD_Y["mtb"]), GREEN) or near(g.px(raw, 120, 2), BLUE):
        raise AssertionError("no list, or the bar still has the colour of the activity")
    shot(s, "2 list")
    s.tap(20, 47)                                      # back: nothing changes
    s.until("Home of road again", lambda r: home(r, BLUE))
    for name, colour in (("gravel", ORANGE), ("trekking", YELLOW), ("mtb", GREEN)):
        pick(s, name)
        want(s, name, colour)
        shot(s, "3 " + name)
    for x1, x2 in ((210, 40), (40, 210)):              # a swipe: neither another activity nor a tap
        s.drag(x1, 160, x2, 160)
        want(s, "mtb", GREEN)
    s.drag(28, 288, 200, 288)                          # nor does one over the icons open a page
    want(s, "mtb", GREEN)
    s.cmd("t 0")                                       # the night: Home stays as it is
    s.wait(12)
    want(s, "mtb", GREEN)
    s.tap(120, 160)                                    # a tap opens it
    shot(s, "4 activity night")
    if home(s.step(), GREEN):
        raise AssertionError("the tap opens nothing")
    s.tap(20, 47)
    s.until("Home", lambda r: home(r, GREEN))
    s.restart()                                        # kept after a restart (which sets the day theme)
    s.until("Home after a restart", lambda r: home(r, GREEN))


def info(s):                                           # what the rows of Home used to say is on the pages
    s.home()
    s.tap(g.SENSORS, g.HOME_Y)
    for y in (173, 227):                               # a shifter and a strap that are awake
        s.tap(120, 283)
        s.tap(120, 97)
        s.tap(120, y)
    for name, n in (("no number of sensors", 25), ("no number of sensors, connected", 150)):
        s.until(name, lambda r: ink(r, 180, 236) > 10, n)
        shot(s, "8 sensors %d" % n)
        s.wait(120)
    s.tap(20, 47)
    s.tap(g.TRAINING, g.HOME_Y)
    s.tap(120, 97)                                     # Distance: the row says how far
    s.wait(5)
    shot(s, "8 goal")


def many(s):                                           # all the activities: the list scrolls, the last one can be chosen
    s.home()
    s.tap(g.SETTINGS, g.HOME_Y)
    s.tap(120, 211)                                    # Activities
    s.tap(120, 283)                                    # New activity: its page opens
    shot(s, "9 new")
    s.tap(20, 47)
    s.tap(20, 47)
    s.tap(20, 47)
    s.until("Home of road", lambda r: home(r, BLUE))
    road = s.step()
    hold(s)
    shot(s, "9 list")
    s.drag(120, 280, 120, 60)
    s.wait(10)
    shot(s, "9 list end")
    s.tap(120, 280)
    s.until("Home of the new one", lambda r: home(r, BLUE) and any(g.px(r, x, 200) != g.px(road, x, 200) for x in range(40, 200)))
    shot(s, "9 new in use")


def files(s):                                          # a card with a route and rides
    s.home()
    s.tap(g.HISTORY, g.HOME_Y)
    s.until("the number of rides", lambda r: ink(r, 170, 236) > 10)
    shot(s, "a history")
    s.tap(20, 47)
    s.tap(g.ROUTES, g.HOME_Y)
    p.at_rest(s)
    shot(s, "a routes")
    s.tap(100, 124)
    p.at_rest(s)
    shot(s, "a route")
    s.tap(120, 283)
    s.wait(15)
    s.tap(120, 124)                                    # for a ride on the road
    s.wait(10)
    shot(s, "a route chosen")
    s.key(1)                                           # the left key goes back
    s.key(1)
    s.key(1)
    s.key(1)
    s.until("Home", lambda r: home(r, BLUE))
    s.tap(g.ROUTES, g.HOME_Y)
    p.at_rest(s)
    shot(s, "a route used")
    if sum(1 for y in range(68, 84) for x in range(10, 230) if g.px(s.step(), x, y)[1] < 20) < 40:
        raise AssertionError("the page does not say which route is in use")


def icons(s):
    s.home()
    seen = []
    for i, x in enumerate(g.HOME_X):
        s.tap(x, g.HOME_Y)
        raw = s.step()
        shot(s, "5 page %d" % i)
        if home(raw, BLUE) or raw in seen:
            raise AssertionError("icon %d" % i)
        seen.append(raw)
        s.tap(20, 47)
        s.until("Home", lambda r: home(r, BLUE))


def paused(s, settings=False):
    s.home()
    pick(s, "gravel")
    s.cmd(v.RIDE)
    s.wait(25)
    s.cmd("v 0")
    g.pause(s)                                         # paused by hand
    s.wait(8)
    if settings:
        s.tap(120, 232)
        s.wait(5)
    s.cmd("v 20")
    if settings:
        s.wait(10)
        s.cmd(v.LEFT)                                  # back on the pause page before the question, which stays for 8 s only
    s.until("You are moving", lambda r: g.px(r, 4, 200)[1] < 40, 120)
    s.wait(3)
    want(s, "gravel")


def resume_touch(s, settings=False):
    paused(s, settings)
    shot(s, "6 moving")
    s.tap(120, 170)                                    # Resume
    s.until("the red dot of a ride that goes on", lambda r: any(g.px(r, x, 14)[0] > 20 and g.px(r, x, 14)[1] < 25 for x in range(44, 66)))   # beside the clock, whose width changes
    want(s, "gravel")


def resume_settings(s): resume_touch(s, True)


def end(s, y):
    s.home()
    pick(s, "gravel")
    s.cmd(v.RIDE)
    s.wait(25)
    s.cmd("k 2 1")
    s.wait(10)
    s.tap(120, y)
    if y < 200:
        shot(s, "7 saved")
        if near(g.px(s.step(), 120, 2), ORANGE):
            raise AssertionError("the bar over the summary has the colour of the activity")
        s.tap(120, 287)                                # Close
    s.wait(20)
    want(s, "gravel", ORANGE)


def end_save(s): end(s, 170)
def end_discard(s): end(s, 218)


def run(case, bad):
    s = elev.Sim(True) if case is files else v.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as e:
        g.png(s.step(), os.path.join(g.APP, "home_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/home_page_%s.png)" % (case.__name__, e, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (choose, icons, info, many, files, resume_touch, resume_settings, end_save, end_discard)], bad)
    sys.exit("\n".join(bad) if bad else 0)
