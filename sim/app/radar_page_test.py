#!/usr/bin/env python3
"""The cars of a bike radar on the ride pages, in the firmware simulator: paired from Settings > Sensors, seen as dots on the
right edge, and a warning when the radar gives no data.

    make radar-page-test      (builds build/appsim first; not part of `make check`)

The radar and the cars are made up (commands x and y of sim_app.c), in the pages of the ANT+ profile: this checks the reading
and the screen, not the radio. No maps and no network needed. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guide_shots as g
import newver_page_test as v
from sensors_page_test import shot

EDGE = range(34, 310)


def green_line(raw): return sum(1 for y in EDGE if (lambda c: c[1] > 25 and c[0] < 12)(g.px(raw, 238, y))) > 200
def amber(c): return c[0] > 24 and 32 < c[1] < 52 and c[2] < 8
def red(c): return c[0] > 22 and c[1] < 20 and c[2] < 12


def rows(raw, colour, x=232):                          # where the dots are, in the column of their centres
    return [y for y in EDGE if colour(g.px(raw, x, y))]


def dots(raw, colour):                                 # how many separate ones
    r = rows(raw, colour)
    return sum(1 for i, y in enumerate(r) if not i or y - r[i - 1] > 1)


def mark(raw): return len([y for y in rows(raw, red, 227) if y < 56]) > 15
def strip(raw): return sum(1 for x in range(10, 220) if red(g.px(raw, x, 34))) > 150


def paired(s):
    s.home()
    s.tap(g.SENSORS, g.HOME_Y)                         # Sensors
    s.tap(120, 283)                                    # Add sensor
    s.tap(120, 97)                                     # every kind
    shot(s, "1 found")
    s.tap(120, 281)                                    # the last one: radar
    s.wait(35)
    s.tap(120, 100)
    s.wait(5)
    shot(s, "2 radar")
    s.cmd(v.LEFT)
    s.wait(5)
    s.cmd(v.LEFT)
    s.wait(5)
    if green_line(s.step()):
        raise AssertionError("the line on Home")
    s.cmd(v.RIDE)


def cars(s):
    paired(s)
    s.until("the green line", green_line)
    shot(s, "3 clear")
    s.cmd("y 1")
    s.until("a car", lambda r: dots(r, amber) == 1 and not green_line(r))
    first = rows(s.step(), amber)[0]
    s.wait(60)
    if not rows(s.step(), amber)[0] < first - 30:
        raise AssertionError("the car does not come near")
    s.cmd("y 2")
    s.until("a fast car", lambda r: dots(r, red) == 1 and dots(r, amber) == 1)
    shot(s, "4 slow and fast")
    s.cmd("y 0")
    s.until("no car", green_line)
    s.cmd("y 3")
    s.until("three cars", lambda r: dots(r, amber) == 3)
    shot(s, "5 three")
    low = rows(s.step(), amber)[-1]
    s.until("half a gap", lambda r: rows(r, amber)[-1] <= low - 17)
    s.cmd("y 3")                                       # more than four: the second page; between the dots of the first three
    s.until("six cars", lambda r: dots(r, amber) >= 5)
    shot(s, "6 six")
    s.until("all passed", green_line, 300)


def silent(s):
    paired(s)
    s.until("the green line", green_line)
    s.cmd("y 1")
    s.until("a car", lambda r: dots(r, amber) == 1)
    s.cmd("x 440 0")                                   # the radar goes silent with a car behind
    s.until("the warning", lambda r: mark(r) and strip(r) and not rows(r, amber), 45)
    shot(s, "7 silent")
    s.tap(120, 60)                                     # closed: the mark stays
    s.until("the mark alone", lambda r: mark(r) and not strip(r) and not green_line(r))
    shot(s, "8 closed")
    s.cmd("x 440 1")
    s.until("back", lambda r: not mark(r), 400)
    s.wait(20)                                         # the warning is looked at once a second
    s.cmd("y 4")
    s.until("the fault", lambda r: mark(r) and strip(r))
    shot(s, "9 fault")
    s.cmd("y 0")                                       # the car of before may still be there
    s.cmd("y 1")
    s.wait(10)
    if rows(s.step(), amber):
        raise AssertionError("a car from a radar in error")
    s.cmd("y 4")
    s.until("works again", lambda r: dots(r, amber) == 1 and not strip(r))


def run(case, bad):
    s = v.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as e:
        g.png(s.step(), os.path.join(g.APP, "radar_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/radar_page_%s.png)" % (case.__name__, e, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (cars, silent)], bad)
    sys.exit("\n".join(bad) if bad else 0)
