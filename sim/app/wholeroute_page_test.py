#!/usr/bin/env python3
"""The key for the whole route in the firmware simulator: there and back; a tap on the map does nothing; and the zoom out as far as it goes.

    make wholeroute-page-test      (builds build/appsim first; not part of `make check`)

No maps needed. The cases run at the same time. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import editor_page_test as e
import guide_shots as g
import phone_page_test as p
import turn_page_test as t

LOOP = tuple((45.6940 + a, 9.6600 + b) for a, b in ((0, 0), (0.05, 0), (0.05, 0.05), (0.02, 0.05)))   # 5.6 km up, 3.9 km right, 3.3 km down
MAP = (30, 256)                                        # the rows of the map


def count(raw, test, x0=0, x1=240):
    return sum(1 for y in range(*MAP) for x in range(x0, x1) if test(*g.px(raw, x, y)))


def end(raw): return count(raw, lambda r, gr, b: r > 25 and 8 < gr < 16 and b < 9, 50)   # its red square; the compass is red too
def whole(raw): return end(raw) > 50 and not buttons(raw)   # the end of the route is kilometres away
def buttons(raw): return sum(1 for y in range(186, 250) for x in range(208, 232) if g.px(raw, x, y) == (31, 63, 31)) > 500
def usual(raw): return t.scale(raw) == 100 and end(raw) == 0 and buttons(raw)
def view(raw): return [g.px(raw, x, y) for y in range(*MAP) for x in range(0, 240)]
def recenter(raw): return e.blue(raw, 70, 90, 220, 240) > 0.5 or sum(1 for x in range(68, 78) if g.px(raw, x, 230)[2] > 27 and g.px(raw, x, 230)[0] < 12) > 5


def give_key(s):                                       # from Home, Settings > Buttons: during a ride, power key: Whole route
    s.tap(g.SETTINGS, g.HOME_Y)
    for _ in range(4):
        s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 227)
    p.at_rest(s)
    s.tap(120, 247)
    p.at_rest(s)
    s.tap(120, 306)
    for _ in range(3):
        s.key(1)


def ride(s):
    s.cmd("t 1")
    s.wait(50)                                         # boot screen
    s.english()
    for _ in range(2):                                 # Next, Next: Home
        s.tap(120, 282)
    give_key(s)
    s.key(2)                                           # the ride starts
    s.cmd("r")
    s.cmd("v 40")


def begin(s):
    ride(s)
    t.to_map(s)
    s.until("the usual map", usual)


def bar(raw):                                          # the length of the scale bar, px
    return max(sum(1 for x in range(8, 90) if max(g.px(raw, x, y)[::2]) < 8) for y in range(245, 252))


def key(s): s.key(0)


def there_and_back(s):
    begin(s)
    s.press(150, 150)
    s.wait(30)
    assert usual(s.step()), "a tap on the map did something"
    key(s)
    s.until("the whole route", whole, 60)
    s.press(150, 150)
    s.wait(30)
    assert whole(s.step()), "a tap on the whole route did something"
    s.shot_to("whole")
    a = s.step()
    s.cmd("v 100")
    s.wait(150)                                        # the rider goes on, the picture stays, the arrow moves
    assert whole(s.step()), "the picture went away by itself"
    s.shot_to("later")
    s.cmd("v 0")                                       # the pause and the resume that come by themselves
    s.wait(60)
    assert whole(s.step()), "gone with the automatic pause"
    s.cmd("v 100")
    s.wait(60)
    assert whole(s.step()), "gone with the resume"
    assert view(s.step()) != view(a), "nothing moved"
    key(s)
    s.until("the usual map again", usual, 60)
    s.shot_to("back")
    s.tap(20, 50)                                      # the compass: north up, then the whole route and back by the compass
    key(s)
    s.until("the whole route again", whole, 60)
    s.tap(20, 50)
    s.until("back by the compass", usual, 60)


def drag(s):                                           # a drag moves only the usual map; from a dragged map the way back is to the rider
    begin(s)
    s.cmd("v 0")
    s.drag(150, 100, 150, 180)
    s.until("dragged, with Recenter", recenter, 60)
    assert not whole(s.step())
    key(s)
    s.until("the whole route", lambda r: whole(r) and not recenter(r), 60)
    s.drag(150, 100, 150, 180)
    s.wait(20)
    assert whole(s.step()) and not recenter(s.step()), "the drag did something"
    key(s)
    s.until("the usual map, not dragged", lambda r: usual(r) and not recenter(r), 60)


def other_page(s):                                     # another page and back: the usual map, with its buttons
    begin(s)
    s.cmd("v 0")
    key(s)
    s.until("the whole route", whole, 60)
    s.key(1)
    s.until("another page", lambda r: not whole(r), 60)
    for _ in range(9):
        s.key(1)
        s.wait(10)
        if usual(s.step()):
            break
    else:
        raise AssertionError("the usual map did not come back")
    s.key(1)
    s.until("a page without the map", lambda r: not buttons(r), 60)
    key(s)                                             # there it does nothing, and the map is as usual afterwards
    s.wait(30)
    assert not buttons(s.step()) and not whole(s.step()), "the key did something on a page without the map"
    for _ in range(9):
        s.key(1)
        s.wait(10)
        assert not whole(s.step()), "the whole route came later"
        if usual(s.step()):
            return
    raise AssertionError("the usual map did not come back again")


def far(s):                                            # "-" from 100 m to 5 km and no further; the whole route and back to 5 km
    begin(s)
    s.cmd("v 0")
    for px in (59, 74, 74, 74, 37, 46, 46):            # 200 m, 500 m, 1 km, 2 km, 2 km (twice as far), 5 km, 5 km
        s.press(220, 238)
        s.wait(12)
        assert abs(bar(s.step()) - px) <= 2, "bar of %d px, not %d" % (bar(s.step()), px)
    s.shot_to("5km")
    key(s)
    s.until("the whole route", whole, 60)
    key(s)
    s.until("5 km again", lambda r: buttons(r) and abs(bar(r) - 46) <= 2, 60)
    s.press(220, 198)                                  # "+"
    s.until("closer again", lambda r: abs(bar(r) - 37) <= 2, 60)


def no_route(s):                                       # nothing to show: nothing happens
    ride(s)
    for _ in range(3):
        s.key(1)
    s.until("the map", buttons)
    a = view(s.step())
    key(s)
    s.wait(30)
    assert view(s.step()) == a, "the key did something"


def run(case, bad):
    s = t.Sim(route=LOOP, load=case is not no_route)
    s.shot_to = lambda name: (s.wait(5), g.png(s.step(), os.path.join(g.APP, "wholeroute_page_%s_%s.png" % (case.__name__, name))))
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as x:
        g.png(s.step(), os.path.join(g.APP, "wholeroute_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/wholeroute_page_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (there_and_back, drag, other_page, far, no_route)], bad)
    sys.exit("\n".join(bad) if bad else 0)
