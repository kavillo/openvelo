#!/usr/bin/env python3
"""Opens the settings from the pause page in the firmware simulator: the data pages change in the ride that goes on, and
what would break the recording stays closed.

    make pause-settings-test      (builds build/appsim first; not part of `make check`)

No maps needed; the cases run at the same time. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import editor_page_test as e
import guide_shots as g
import phone_page_test as p
from download_key_test import riding

LEFT, RIDE = "k 1 0", "k 2 0"


def shot(s, name):                                     # OV_SHOTS=dir: the screens, to look at
    if os.environ.get("OV_SHOTS"):
        g.png(s.step(), os.path.join(os.environ["OV_SHOTS"], name + ".png"))


def paused(raw): return p.red(raw, 74, 104) > 20 and e.blue(raw, 20, 60, 262, 304) > 0.8   # "End ride" and "Resume"
def hole(raw): return riding(raw) and e.dark(raw, 4, 116, 206, 256) == 0 and e.dark(raw, 124, 236, 206, 256) > 20
def dimmed(raw): return g.px(raw, 4, 300)[0] < 20      # a window is open


def pause(s):
    s.cmd("t 1")
    s.wait(50)                                         # boot screen
    s.english()
    for _ in range(2):                                 # Next, Next
        s.tap(120, 282)
    s.cmd("v 0")
    s.cmd(RIDE)
    s.until("the ride", riding)
    s.wait(10)
    shot(s, "0 ride")
    s.cmd(RIDE)
    s.until("the pause page", paused)
    assert e.dark(s.step(), 60, 180, 32, 48) > 40, "the name of the activity is missing"


def settings(s):
    pause(s)
    shot(s, "1 pause")
    s.tap(120, 223)                                    # the gear
    s.until("the settings", lambda r: not paused(r))
    shot(s, "2 settings")


def pages(s):                                          # Activities > Road > Data pages
    settings(s)
    s.tap(120, 211)
    s.tap(120, 110)
    s.drag(120, 280, 120, 60)
    s.tap(120, 215)


def back(s):                                           # one step at a time, down to the pause page
    for _ in range(9):
        if paused(s.step()):
            return
        s.cmd(LEFT)
        s.wait(6)
    raise AssertionError("no way back to the pause page")


def delete(s):                                         # a value of the page on the screen goes; the same ride shows it
    pages(s)
    s.tap(120, 95)
    s.until("the page", e.no_undo)
    s.tap(60, 200)
    s.tap(210, 298)
    s.until("deleted", e.undo)
    s.wait(30)                                         # the covered page of the ride has its ticks meanwhile
    shot(s, "3 editor")
    back(s)
    s.cmd(RIDE)
    s.until("the free cell in the ride", hole)
    shot(s, "4 changed ride")


def at_once(s):                                        # Resume from the top of the stack: all closes, nothing is lost
    pages(s)
    s.tap(120, 95)
    s.until("the page", e.no_undo)
    s.tap(60, 200)
    s.tap(210, 298)
    s.until("deleted", e.undo)
    s.cmd("k 2 2")                                     # held: end the ride?
    s.cmd("k 2 3")
    s.until("the question", dimmed)
    s.cmd(LEFT)                                        # cancelled
    s.until("the editor again", e.undo)
    back(s)
    s.press(120, 283)                                  # Resume; press: standing still, the ride pauses by itself after 3 s
    s.until("the free cell in the ride", hole)


def page_off(s):                                       # the page the ride was on is switched off
    pages(s)
    s.tap(120, 95)
    s.until("the page", e.is_on)
    s.tap(210, 298)
    s.until("page off", e.is_off)
    back(s)
    s.cmd(RIDE)
    s.until("another page", lambda r: riding(r) and e.dark(r, 4, 236, 40, 300) > 200)
    shot(s, "5 other page")
    s.cmd("k 1 0")                                     # next page: still alive
    s.wait(10)
    assert riding(s.step())


def closed(s):                                         # what waits for the end of the ride
    settings(s)
    s.tap(120, 211)                                    # Activities: the switch of the one in use
    s.wait(5)
    before = e.blue(s.step(), 160, 200, 100, 122)
    s.press(178, 110)
    s.wait(5)
    shot(s, "6 in use")
    s.wait(40)
    assert abs(e.blue(s.step(), 160, 200, 100, 122) - before) < 0.05, "the activity in use was hidden"
    s.cmd(LEFT)
    s.wait(10)
    for _ in range(3):
        s.drag(120, 280, 120, 60)
    p.at_rest(s)
    shot(s, "7 end of settings")
    s.tap(120, 171)                                    # Connections
    shot(s, "8 connections")
    s.cmd(LEFT)
    s.wait(10)
    s.tap(120, 283)                                    # System
    shot(s, "9 system")
    s.cmd(LEFT)
    s.wait(10)
    back(s)
    s.cmd(RIDE)
    s.until("the ride goes on", riding)


def language(s):                                       # the pages of the ride are written again
    settings(s)
    for _ in range(3):
        s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 115)                                    # Language and region
    s.tap(120, 97)
    s.tap(120, 97)                                     # another language
    shot(s, "a language")
    back(s)
    s.cmd(RIDE)
    s.until("the ride goes on", riding)
    s.wait(10)
    shot(s, "b ride in it")


def moving(s):                                         # "Moving: resume?" waits while the settings are in use
    pause(s)
    s.cmd("r")
    s.cmd("v 18")
    s.press(120, 223)                                  # the gear, before the question
    s.until("the settings", lambda r: not paused(r))
    for _ in range(6):                                 # ten seconds and more of use
        s.drag(120, 250, 120, 150)
        assert not dimmed(s.step()), "the question over settings in use"
    s.cmd(LEFT)
    s.until("the question on the pause page", dimmed)
    shot(s, "c moving")


def left_alone(s):                                     # the rider forgot them and rides: asked there too
    pause(s)
    s.cmd("r")
    s.cmd("v 18")
    s.press(120, 223)
    s.until("the settings", lambda r: not paused(r))
    s.wait(150)
    assert not dimmed(s.step()), "asked too early"
    s.until("the question after 30 seconds", dimmed, 250)
    s.cmd(RIDE)                                        # resumes
    s.until("the ride goes on", riding)


def run(case, bad):
    s = p.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as x:
        g.png(s.step(), os.path.join(g.APP, "pause_settings_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/pause_settings_%s.png)" % (case.__name__, x, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (delete, at_once, page_off, closed, language, moving, left_alone)], bad)
    sys.exit("\n".join(bad) if bad else 0)
