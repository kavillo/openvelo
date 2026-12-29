#!/usr/bin/env python3
"""The menu of a ride in the firmware simulator: the ride goes on under it, "Pause" is one of its buttons, and an automatic
pause comes and goes without closing what is open.

    make ride-menu-test      (builds build/appsim first; not part of `make check`)

No maps needed. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import editor_page_test as e
import guide_shots as g
import phone_page_test as p
from pause_settings_test import LEFT, RIDE, dimmed, shot


def bar(raw):                                          # the dot beside the clock: "red" records, "amber" is a pause
    c = [g.px(raw, x, 14) for x in range(44, 70)]
    return "red" if any(r > 20 and gr < 25 for r, gr, b in c) else "amber" if any(r > 24 and 25 <= gr < 50 and b < 12 for r, gr, b in c) else ""


def menu(raw): return p.red(raw, 74, 104) > 20         # "End ride"
def resume(raw): return menu(raw) and e.blue(raw, 20, 60, 262, 304) > 0.8
def arrow(raw): return e.dark(raw, 10, 34, 34, 64) > 10
def status(raw): return bytes(b for y in range(48, 66) for x in range(50, 190) for b in g.px(raw, x, y))


def ride(s, kmh=20):
    s.cmd("t 1")
    s.wait(50)                                         # boot screen
    s.english()
    for _ in range(2):                                 # Next, Next
        s.tap(120, 282)
    s.cmd("r")
    s.cmd("v %d" % kmh)
    s.cmd(RIDE)
    s.until("the ride", lambda r: bar(r) == "red", 60)
    s.wait(10)


def opened(s):
    s.cmd(RIDE)
    s.until("the menu", menu, 30)


def closed(s, what): s.until(what, lambda r: not menu(r) and not dimmed(r), 30)


def goes_on(s):                                        # it records with the menu open; three ways to close it
    ride(s)
    opened(s)
    shot(s, "1 menu")
    a = s.step()
    assert not resume(a) and arrow(a)
    s.wait(40)
    b = s.step()
    assert bar(b) == "red" and status(a) != status(b), "the time of the ride stands still"
    s.cmd(RIDE)
    closed(s, "closed by the right key")
    opened(s)
    s.cmd(LEFT)
    closed(s, "closed by the left key")
    opened(s)
    s.tap(22, 48)
    closed(s, "closed by the arrow")
    s.wait(5)
    assert bar(s.step()) == "red"


def pauses(s):                                         # the button: paused until "Resume", also if the bike moves
    ride(s)
    opened(s)
    s.press(120, 283)
    s.until("paused", resume, 30)
    shot(s, "2 paused")
    assert bar(s.step()) == "amber" and not arrow(s.step())
    s.cmd(LEFT)
    s.wait(5)
    assert resume(s.step()), "the left key closed the pause"
    s.until("You are moving", dimmed, 120)
    s.cmd(RIDE)
    s.until("the ride again", lambda r: bar(r) == "red" and not menu(r) and not dimmed(r), 30)


def lights(s):                                         # a stop with the settings open: pause and resume leave them there
    ride(s)
    opened(s)
    s.tap(120, 223)                                    # the gear
    s.until("the settings", lambda r: not menu(r), 30)
    before = [g.px(s.step(), x, 48) for x in range(240)]
    s.cmd("v 0")
    s.until("the automatic pause", lambda r: bar(r) == "amber", 120)
    s.wait(15)
    shot(s, "3 settings, auto pause")
    s.cmd("v 20")
    s.until("on again", lambda r: bar(r) == "red", 120)
    s.wait(5)
    assert [g.px(s.step(), x, 48) for x in range(240)] == before, "the settings were closed"
    s.cmd(LEFT)
    s.until("the menu", menu, 30)


def auto(s):                                           # the menu in an automatic pause: it does not hold it, "Pause" does
    ride(s, 0)
    s.until("the automatic pause", lambda r: bar(r) == "amber", 120)
    s.wait(15)                                         # the big sign
    opened(s)
    s.wait(15)
    a = s.step()
    shot(s, "4 menu, auto pause")
    assert not resume(a) and not any(g.px(a, x, y)[0] > 24 and 25 <= g.px(a, x, y)[1] < 50 and g.px(a, x, y)[2] < 12
                                     for x in range(98, 142, 2) for y in range(140, 184, 2)), "the sign of the pause is over the menu"
    s.cmd("v 20")
    s.until("on again by itself, the menu open", lambda r: bar(r) == "red" and menu(r), 120)
    s.cmd("v 0")
    s.until("the automatic pause again", lambda r: bar(r) == "amber", 120)
    s.press(120, 283)
    s.until("held", resume, 30)
    s.cmd("v 20")
    s.until("You are moving", dimmed, 120)
    assert bar(s.step()) != "red"


def lock(s):                                           # the lock is over the page of the ride, not over the menu
    ride(s)
    opened(s)
    s.tap(45, 223)
    closed(s, "the ride under the lock")
    shot(s, "5 locked")
    s.press(120, 283)
    s.wait(5)
    assert bar(s.step()) == "red"


def end(s):                                            # "End ride" asks while the ride goes on
    ride(s)
    opened(s)
    s.tap(120, 89)
    s.until("the question", dimmed, 30)
    s.cmd(LEFT)
    closed(s, "cancelled")
    assert bar(s.step()) == "red"


def run(case, bad):
    s = p.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as x:
        g.png(s.step(), os.path.join(g.APP, "ride_menu_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/ride_menu_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (goes_on, pauses, lights, auto, lock, end)], bad)
    sys.exit("\n".join(bad) if bad else 0)
