#!/usr/bin/env python3
"""Two bikes with a shifter each, in the firmware simulator: each shifter gets its activity in Settings > Sensors, and after
a restart the unit offers the activity of the one it finds, asks which one when it finds both, and otherwise stays quiet.

    make sensors-page-test      (builds build/appsim first; not part of `make check`)

The shifters are made up (command x of sim_app.c): this checks the pages and the turns, not the radio. No maps and no
network needed; the cases run at the same time. Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guide_shots as g
import newver_page_test as v
import phone_page_test as p

A, B = 101, 202                                        # the two shifters


def awake(num, on=True): return "x %d %d" % (num, on)


def shot(s, name):                                     # OV_SHOTS=dir: the screens, to look at
    if os.environ.get("OV_SHOTS"):
        g.png(s.step(), os.path.join(os.environ["OV_SHOTS"], name + ".png"))


def dimmed(raw):                                       # a window is open, over a light page or over Home in any colour
    r, gr, b = g.px(raw, 4, 300)
    return r < 20 and b < 22 and not (gr > 25 and r * 3 < gr)


def orange(raw):                                       # Home has the colour of Gravel; Road is blue
    r, _, b = g.px(raw, 40, 192)
    return r > b


def green(raw, y):                                     # "Connected" in the row of a sensor
    return sum(1 for j in range(y - 5, y + 6) for x in range(40, 110)
               if (lambda c: c[1] > 20 and c[0] < 12 and c[2] < 14)(g.px(raw, x, j))) > 40


class Sim(v.Sim):
    def pair(self, a, b):                              # a, b: rows of the list of activities (0 = none) for the two shifters
        self.home()
        self.cmd(awake(A, False))
        self.cmd(awake(B, False))
        self.tap(g.SENSORS, g.HOME_Y)                 # Sensors
        self.wait(10)                                  # the first row shows for a moment that it can be swiped
        shot(self, "1 sensors")
        for y, row in ((100, a), (160, b)):
            if row:
                self.tap(120, y)
                shot(self, "2 sensor")
                self.tap(120, 148)                     # Suggested activity
                shot(self, "3 which activity")
                self.tap(120, 97 + 54 * row)
                self.cmd(v.LEFT)
                self.wait(5)
        shot(self, "4 sensors")

    def on(self, *who):                                # turned on again, with these shifters awake
        self.restart()                                 # about five seconds
        for num in who:
            self.cmd(awake(num))

    def quiet(self, what, seconds):
        end = g.time.time() + seconds
        while g.time.time() < end:
            if dimmed(self.step()):
                raise AssertionError("window seen: " + what)
            g.time.sleep(0.2)


def one(s):                                            # Gravel's shifter: offered when the wait ends, not before; "Switch" selects it
    s.pair(2, 3)
    s.on(A)
    s.quiet("before the wait ends", 20)
    s.until("the offer", dimmed, 120)
    s.wait(3)
    shot(s, "5 one found")
    s.press(120, 180)
    s.until("Gravel on Home", lambda r: not dimmed(r) and orange(r))
    s.wait(5)
    shot(s, "6 switched")
    s.quiet("a second time", 6)


def other(s):                                          # the second shifter has its turn when the first does not answer
    s.pair(1, 2)                                       # Road is in use: its shifter is looked for first
    s.on(B)
    s.until("the offer", dimmed, 350)
    s.press(120, 228)                                  # Cancel: everything stays
    s.until("Road on Home", lambda r: not dimmed(r) and not orange(r))


def both(s):                                           # both bikes there: which one? No need to wait for the time to end
    s.pair(3, 2)
    s.on(A, B)
    s.until("the question", dimmed, 200)
    s.wait(3)
    shot(s, "7 both found")
    s.press(120, 155)                                  # the first button: Gravel
    s.until("Gravel on Home", lambda r: not dimmed(r) and orange(r))
    s.tap(g.SENSORS, g.HOME_Y)
    shot(s, "8 after the choice")


def in_use(s):                                         # the activity is selected already
    s.pair(1, 2)
    s.on(A)
    s.quiet("the activity in use", 32)


def ride(s):                                           # the rider did not wait
    s.pair(2, 3)
    s.on(A)
    s.wait(20)
    s.cmd(v.RIDE)
    s.quiet("in a ride", 32)


def off(s):
    s.pair(2, 3)
    s.tap(120, 221)                                    # Wait at power-on
    shot(s, "9 wait")
    s.tap(120, 97)                                     # Off
    shot(s, "91 off")
    s.on(A)
    s.quiet("switched off", 32)


def search(s):                                         # the shifter and the strap that are always there, paired from the page
    s.home()
    s.tap(g.SENSORS, g.HOME_Y)                         # Sensors
    for y, name in ((173, "shifter"), (227, "strap")):
        s.tap(120, 283)                                # Add sensor
        s.tap(120, 97)                                 # every kind
        shot(s, "a0 found " + name)
        s.tap(120, y)                                  # back to the list of sensors
    s.until("both connected", lambda r: green(r, 109) and green(r, 171), 150)
    for y, row in ((100, 2), (160, 3)):                # Gravel, MTB
        s.tap(120, y)
        shot(s, "a1 sensor %d" % row)
        s.tap(120, 148)
        s.tap(120, 97 + 54 * row)
        s.cmd(v.LEFT)
        s.wait(5)
    shot(s, "a2 paired")
    s.cmd("x 870 0")
    s.until("the strap asleep", lambda r: green(r, 109) and not green(r, 171))
    s.cmd("x 870 1")
    s.cmd("q")                                         # off and on: still paired, both found
    s.wait(50)
    s.until("the question", dimmed, 200)
    s.wait(3)
    shot(s, "a3 which activity")
    s.press(120, 155)
    s.until("Gravel on Home", lambda r: not dimmed(r) and orange(r))


def run(case, bad):
    s = Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as e:
        g.png(s.step(), os.path.join(g.APP, "sensors_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/sensors_page_%s.png)" % (case.__name__, e, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (one, other, both, in_use, ride, off, search)], bad)
    sys.exit("\n".join(bad) if bad else 0)
