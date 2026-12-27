#!/usr/bin/env python3
"""The service against good and bad networks, and the screen (needs PySide6).  python tests/test_vpn.py"""
import os, sys, threading
from harness import HERE, Stun, Unit, check, failed

got = {}
def run(how):
    s = Stun(how); u = Unit(s); u.call("POST", "start"); second = u.call("POST", "start"); r = u.result(); got[how] = (r, s, u.log(), second); u.end()
jobs = [threading.Thread(target=run, args=(h,)) for h in ("", "silent", "small", "lossy", "moved", "wrong")]
[j.start() for j in jobs]; [j.join() for j in jobs]
r, s, log, second = got[""]
check("everything is good", len(r) == 7 and all(v[0] == "good" for v in r.values()), r); check("no permission was needed here", "without any permission" in r["UDP to a high port"][1], r)
check("packets of WireGuard's size, all well formed", 1452 in s.sizes and not s.bad and len(s.sizes) < 20, (s.sizes, s.bad)); check("one test at a time", second["ok"] is False, second); check("no address in the log", "127.0.0.1:" not in log.replace("listening on 127.0.0.1:", "") and str(s.port) not in log, log)
r = got["silent"][0]; check("no answer: said so, and the rest is not guessed", r["UDP to a high port"][0] == "bad" and r["Big packets"][0] == "unclear", r)
r = got["small"][0]; check("big packets lost: unclear, not bad", r["Big packets"][0] == "unclear" and r["Lost packets"][0] == "good", r)
r = got["lossy"][0]; check("lost packets are counted", r["Lost packets"][0] == "bad" and "5 of 10" in r["Lost packets"][1], r)
r = got["moved"][0]; check("a new way is noticed", "new way" in r["After 25 s of silence"][1], r); r = got["wrong"][0]; check("an answer to another question does not count", r["UDP to a high port"][0] == "bad", r)

import screenkit
out = os.path.join(HERE, "build", "look"); os.makedirs(out, exist_ok=True); check("nothing the unit's Qt 5.1 lacks", not screenkit.lacking(), screenkit.lacking())
s = Stun(); u = Unit(s); c = screenkit.Screen(u, True, out); c.until(lambda: c.find("start")); c.picture("half"); check("half screen: nothing outside", not c.narrow(), c.narrow()); c.place(False); c.wait(0.3); c.picture("start"); check("full screen: nothing outside", not c.narrow(), c.narrow())
check("nothing is sent before it is started", not s.sizes, s.sizes); c.tap("start"); check("it runs", c.until(lambda: c.says("Running")), c.texts()); check("and ends", c.until(lambda: c.says("Again"), 30) and c.says("Answered after"), c.texts()); c.picture("done"); check("results: nothing outside", not c.narrow(), c.narrow()); check("no warnings from the QML", not c.warnings, c.warnings[:4]); u.end()
print("%d failed" % len(failed)); sys.stdout.flush(); os._exit(1 if failed else 0)
