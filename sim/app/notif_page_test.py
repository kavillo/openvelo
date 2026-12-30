#!/usr/bin/env python3
"""The notifications of the last 24 hours and the chosen apps, in the firmware simulator: the pages, and what is in the files.

    make notif-page-test      (builds build/appsim first; not part of `make check`)

The phone is made up (command n of sim_app.c): this checks the pages and the storage, not the Bluetooth.
SHOTS=1 keeps pictures of the pages in build/appsim/notif_*.png.
Standard library only. SPDX-License-Identifier: GPL-3.0-or-later
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guide_shots as g
import phone_page_test as p
from pause_settings_test import RIDE


def path(s, f): return os.path.join(s.tmp.name, "openvelo", f)
def read(s, f):
    try:
        with open(path(s, f), "rb") as h:
            return h.read()
    except FileNotFoundError:
        return b""
def kept(s): return read(s, "cache/notifications.bin")
def apps(s): return read(s, "config/notify-apps.txt")


def shot(s, name):
    if os.environ.get("SHOTS"):
        g.png(s.step(), os.path.join(g.APP, "notif_%s.png" % name))


def again(s):                                          # power off without warning, same card
    s.p.kill()
    s.p.wait()
    s.p = g.subprocess.Popen(s.p.args, stdin=g.subprocess.PIPE, stdout=g.subprocess.PIPE, stderr=g.subprocess.DEVNULL, cwd=g.ROOT)


def open_notif(s):
    p.open_connections(s)
    s.press(200, 257)                                  # Bluetooth on
    s.wait(15)
    s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.tap(120, 177)                                    # Notifications
    s.wait(10)


def control(s):                                        # pulled down from the status bar
    s.drag(120, 8, 120, 120)
    s.wait(8)


def chosen(s):
    open_notif(s)
    s.drag(120, 280, 120, 60)
    p.at_rest(s)
    s.press(200, 285)                                  # Only chosen apps
    s.wait(12)
    s.cmd("n 1")                                       # Messages: met now, off
    s.cmd("n 0")                                       # WhatsApp
    s.cmd("n 7")                                       # a call
    s.wait(15)
    s.drag(120, 280, 120, 60)
    p.at_rest(s)
    shot(s, "apps")
    s.until("the files", lambda r: b"Ci vediamo" in kept(s) and b"MobileSMS" in apps(s), 200)
    assert b"Domani giro" not in kept(s) and b"Chiamata" in kept(s), "a message of an app not chosen was kept"
    assert apps(s).startswith(b"openvelo-notify 1\nchosen 1\ncalls 1\n+\tnet.whatsapp") and b"-\tcom.apple.MobileSMS" in apps(s), apps(s)
    again(s)
    s.wait(60)
    home = s.step()
    s.cmd(RIDE)                                        # in a ride, with the dark theme
    s.cmd("t 0")
    s.cmd("n 1")                                       # still not chosen after the restart: no band, not kept
    s.cmd("n 10")
    s.until("the long message", lambda r: b"prenoto il pranzo" in kept(s), 200)
    assert b"Ci vediamo" in kept(s) and b"Domani giro" not in kept(s), "the restart lost something"
    s.wait(60)
    control(s)
    shot(s, "control")
    s.tap(120, 230)
    s.wait(12)
    shot(s, "in_ride")
    s.tap(20, 48)
    s.wait(8)
    shot(s, "ride")
    assert g.px(s.step(), 120, 60) != g.px(home, 120, 60), "not back in the ride"


def deletes(s):
    open_notif(s)
    for c in ("n 0", "n 11", "n 12", "n 11"):          # now, 20 hours ago twice, 30 hours ago
        s.cmd(c)
    s.until("the file", lambda r: kept(s).count(b"net.whatsapp") == 2, 200)
    s.wait(60)                                         # the band is gone
    control(s)
    s.tap(120, 230)                                    # Notifications, in the control center
    s.wait(12)
    shot(s, "list")
    s.tap(120, 100)
    s.wait(8)
    shot(s, "one")
    s.tap(20, 48)
    s.wait(8)
    s.tap(120, 262)                                    # Delete all
    s.until("question", lambda r: g.px(r, 5, 300)[0] < 20)
    shot(s, "question")
    s.press(120, 170)
    s.until("no file", lambda r: not kept(s))
    s.wait(5)
    shot(s, "empty")
    left = [f for f in os.listdir(path(s, "cache")) if f.startswith("notifications")]
    assert not left, "left behind: %s" % left


def run(case, bad):
    s = p.Sim()
    try:
        case(s)
        print("ok:", case.__name__)
    except Exception as e:
        g.png(s.step(), os.path.join(g.APP, "notif_page_%s.png" % case.__name__))
        bad.append("%s: %s (screen in build/appsim/notif_page_%s.png)" % (case.__name__, e, case.__name__))
    finally:
        s.close()


if __name__ == "__main__":
    bad = []
    g.together(run, [(c,) for c in (chosen, deletes)], bad)
    if bad:
        sys.exit("FAIL " + "; ".join(bad))
    print("PASS: notifications of the last 24 hours, chosen apps")
