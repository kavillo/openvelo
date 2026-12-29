#!/usr/bin/env python3
"""Lists: a touch that scrolls, or that stops a list still moving, opens no row; a tap does, in the firmware simulator.

    make list-touch-test     (builds build/appsim first; not part of `make check`)

The list is Settings. No maps and no network needed. Standard library only.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guide_shots as g
import newver_page_test as v


def part(raw, y0, y1): return raw[g.W * 2 * y0:g.W * 2 * y1]
def title(raw): return part(raw, 30, 62)
def rows(raw): return part(raw, 70, 320)


def frame(s, *c):                                      # one step at about the pace of the device
    r = s.step(list(c))
    time.sleep(0.03)
    return r


def move(s, y0, y1, n, x=60, up=True):
    for i in range(n):
        frame(s, "p %d %d 1" % (x, y0 + (y1 - y0) * i // (n - 1)))
    if up:
        frame(s, "p %d %d 0" % (x, y1))


def flick(s):
    move(s, 280, 150, 5)
    if rows(frame(s)) == rows(frame(s)):
        raise AssertionError("the list does not move after a flick")


def settings(s):
    s.home()
    s.tap(g.SETTINGS, g.HOME_Y)
    s.wait(10)
    return s.step()


def stays(s, first, what):
    s.wait(15)
    if title(s.step()) != title(first):
        raise AssertionError("a row opened: " + what)


def stop(s):                                           # it stops, and opens nothing; the next tap is one again
    first = settings(s)
    flick(s)
    move(s, 200, 200, 5)
    stays(s, first, "touch on a moving list")
    a = s.step()
    s.wait(10)
    if rows(a) != rows(s.step()):
        raise AssertionError("the list was not stopped")
    a = s.step()                                       # where it stopped differs: a tap between two rows is none
    row = next(y for y in range(150, 260) if all(g.px(a, 120, k) == (31, 63, 31) for k in range(y - 8, y - 4)) and g.px(a, 120, y - 9) != (31, 63, 31))
    s.tap(120, row + 8)
    if title(s.step()) == title(first):
        raise AssertionError("a tap after it does nothing")


def hold(s):                                           # stopped with a finger that stays
    first = settings(s)
    flick(s)
    move(s, 200, 200, 25)
    stays(s, first, "long touch on a moving list")


def again(s):                                          # a second scroll begun while it moves
    first = settings(s)
    flick(s)
    move(s, 280, 280, 3, up=False)
    a = rows(frame(s, "p 60 280 1"))
    move(s, 270, 200, 6, up=False)
    if rows(s.step()) == a:
        raise AssertionError("a moving list cannot be scrolled again")
    frame(s, "p 60 200 0")
    stays(s, first, "second scroll")


def back(s):                                           # a button that is not in the list works while the list moves
    settings(s)
    flick(s)
    move(s, 47, 47, 5, x=20)
    s.wait(15)
    if g.px(s.step(), 4, 100)[1] > 40:
        raise AssertionError("the back arrow does nothing while the list moves")


def small(s):                                          # a little up or down is no tap; less than that, or sideways, is
    first = settings(s)
    for d in (7, 9, -7, -9, 14):
        move(s, 200, 200 - d, 6)
        stays(s, first, "%d px" % d)


def tap(s, d):
    first = settings(s)
    move(s, 200, 200 - d, 6)
    s.wait(15)
    if title(s.step()) == title(first):
        raise AssertionError("no tap with %d px" % d)


def tap_still(s): tap(s, 0)
def tap_shaky(s): tap(s, 4)


def short(s):                                          # a list that has nothing to scroll: as before
    s.home()
    s.tap(g.TRAINING, g.HOME_Y)
    first = s.step()
    move(s, 100, 108, 6)
    s.wait(15)
    if title(s.step()) == title(first):
        raise AssertionError("no tap on a short list")


def run(case, bad):
    s = v.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as e:
        g.png(s.step(), os.path.join(g.APP, "list_touch_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/list_touch_%s.png)" % (case.__name__, e, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (stop, hold, again, back, small, tap_still, tap_shaky, short)], bad)
    sys.exit("\n".join(bad) if bad else 0)
