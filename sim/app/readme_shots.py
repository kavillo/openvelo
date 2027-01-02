#!/usr/bin/env python3
"""Takes the pictures of README.md that show what this fork changes (docs/guide/images/fork-*.png), from the firmware simulator.

    sh sim/app/build.sh, then python3 -B sim/app/readme_shots.py [OUTDIR [CASE...]]      (a case: the name of a function below)

"whole_route" needs a card with maps in build/appsim/card and build/appsim/track.txt (see sim/app/run.sh); the others need nothing.
Made-up rides, sensors and messages. The cases run at the same time, about a minute.
Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import elevation_page_test as el
import guide_shots as g
import home_page_test as h
import notif_page_test as n
import phone_page_test as p
import radar_page_test as r
import ride_menu_test as m
import sensors_page_test as se
import turn_page_test as t
import wholeroute_page_test as w

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(g.ROOT, "docs/guide/images")


def save(s, name):
    s.wait(3)
    g.png(s.step(), os.path.join(OUT, "fork-%s.png" % name))
    print(name)


def activities(s):                                     # a long press on Home
    s.home()
    h.hold(s)
    s.wait(10)
    save(s, "activities")


def sensors(s):                                        # two bikes, a shifter each; then one of them is found
    s.pair(2, 3)
    s.wait(40)                                         # the first row has shown that it can be swiped
    save(s, "sensors")
    s.tap(120, 100)
    s.wait(5)
    save(s, "sensor")
    s.on(se.A)
    s.until("the offer", se.dimmed, 350)
    s.wait(3)
    save(s, "sensor-found")


def menu(s):
    m.ride(s)
    s.wait(100)
    m.opened(s)
    save(s, "ride-menu")


def elevation(s):
    s.shot_to = lambda name: None                      # the pictures of its own test
    el.page(s)
    el.go(s, 60)
    s.until("the whole route", lambda q: all(el.filled(q)) and el.coloured(q), 200)
    s.wait(150)
    save(s, "elevation-route")
    el.tap(s, "the next km", lambda q: all(el.filled(q)) and el.coloured(q) > 20)
    save(s, "elevation-1km")


def notifications(s):
    n.open_notif(s)
    for c in ("n 13", "n 14", "n 15"):
        s.cmd(c)
    s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.press(200, 285)                                  # Only chosen apps
    s.wait(12)
    s.cmd("n 1")
    s.wait(80)                                         # the band, if any, is gone
    s.drag(120, 120, 120, 220)                         # from the top of the switches
    s.drag(120, 270, 120, 58)
    p.at_rest(s)
    save(s, "notification-apps")
    n.control(s)
    s.tap(120, 230)
    s.wait(12)
    save(s, "notifications")
    s.tap(120, 100)
    s.wait(8)
    save(s, "notification")


def radar(s):
    r.paired(s)
    s.cmd("v 24")
    s.until("the green line", r.green_line)
    s.cmd("y 3")
    s.until("three cars", lambda q: r.dots(q, r.amber) == 3)
    s.wait(40)
    save(s, "radar")


def buttons(s):                                        # Settings > Buttons > other pages, left key
    s.home()
    s.tap(g.SETTINGS, g.HOME_Y)
    for _ in range(4):
        s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 227)
    for _ in range(3):
        s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 157)
    s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 280)                                    # the last one: Go to the ride
    s.wait(5)
    save(s, "buttons")


def whole_route(s):
    s.cmd("t 1")
    s.wait(50)
    s.english()
    for _ in range(2):
        s.tap(120, 282)
    w.give_key(s)
    s.cmd("v 24")
    s.key(2)
    s.wait(100)
    s.key(2)
    s.tap(196, 224)                                    # the menu: hide the places, the route is easier to see
    s.key(2)
    for _ in range(3):
        s.key(1)
    s.wait(60)
    s.key(0)
    s.wait(30)
    for _ in range(20):                                # a turn card covers the end of the route: a tap closes it
        if not g.turn_card_open(s.step()):
            break
        s.tap(120, 60)
    save(s, "whole-route")


def run(case, sim, bad):
    s = sim()
    try:
        case(s)
    except (AssertionError, SystemExit) as x:
        g.png(s.step(), os.path.join(g.APP, "readme_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/readme_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    cases = [(activities, h.v.Sim), (sensors, se.Sim), (menu, p.Sim), (elevation, el.Sim), (notifications, p.Sim),
             (radar, h.v.Sim), (buttons, h.v.Sim), (whole_route, lambda: g.Sim(OUT))]
    g.together(run, [c for c in cases if not sys.argv[2:] or c[0].__name__ in sys.argv[2:]], bad)
    sys.exit("\n".join(bad) if bad else 0)
