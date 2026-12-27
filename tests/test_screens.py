#!/usr/bin/env python3
"""The real screens in front of the real service and real WireGuard; pictures in build/look. Needs PySide6.  python tests/test_screens.py"""
import os

import numpy
import zxingcpp
from harness import HERE, House, Road, Unit, check, finish
from screenkit import Screen, lacking

out = os.path.join(HERE, "build", "look"); os.makedirs(out, exist_ok=True)
check("nothing the unit's Qt 5.1 lacks", not lacking(), lacking())
h, r, u = House(), Road(), Unit(); s = Screen(u, True, out)
def sane(name):
    s.wait(0.3); s.picture(name); check(name + ": nothing outside the screen", not s.narrow(), s.narrow())
    low = [i.property("label") for i in s.items() if i.property("label") and i.mapToScene(i.boundingRect().bottomLeft()).y() > 84 + s.plane.property("safeHeight")]
    check(name + ": every button can be reached", not low, low)
def pixels(p):
    from PySide6.QtGui import QImage
    i = QImage(p).convertToFormat(QImage.Format.Format_Grayscale8); return numpy.frombuffer(i.constBits(), numpy.uint8).reshape(i.height(), i.bytesPerLine())[:, :i.width()].copy()
def state(): i = s.find("state"); return i.property("text") if i else ""
def typed(text):
    for c in text:
        n = c.lower()
        if c.isalpha() and s.find("keys").property("signs") or not c.isalpha() and not s.find("key:" + n): s.tap("key:SIGNS", 0.02)
        if c.isalpha() and c.isupper() != bool(s.find("keys").property("caps")): s.tap("key:CAPS", 0.02)
        s.tap("key:" + n, 0.01)
def shows(i): return s.find("typed:%d" % i).property("text")
s.until(lambda: s.find("key")); check("not set up", state() == "Not set up yet"); sane("new-half"); s.place(False); sane("new")
s.tap("key"); check("the car's key", s.until(lambda: s.find("keytext") and s.find("keytext").property("text").replace(" ", "") == u.state()["key"]), s.texts()); sane("key")
got = zxingcpp.read_barcodes(pixels(os.path.join(out, "key.png")))
check("a scanner reads it off the screen", [g.text for g in got] == [u.state()["key"]], got); h.know(u.state()["key"])
s.tap("next"); s.until(lambda: s.find("keys")); sane("server"); typed("127.0.0.1:%d" % r.port); check("typed", shows(0) == "127.0.0.1:%d|" % r.port, shows(0)); s.tap("key:NEXT")
typed(h.pub[:-4]); check("counted", s.says("40 of 44"), s.texts()); sane("server-key"); typed(h.pub[-4:-1] + "X"); s.tap("key:NEXT"); typed(h.CAR); s.tap("key:NEXT")
check("a mistake in the key: said, at the key", s.until(lambda: s.says("44 letters, with =")) and shows(1).endswith("|"), s.texts()); sane("server-wrong")
s.tap("key:DEL"); typed("="); s.tap("field:2"); s.tap("key:NEXT"); check("connected", s.until(lambda: state() == "Connected"), (state(), u.log())); sane("up"); s.place(True); sane("up-half"); s.place(False); s.wait(0.3)
s.tap("switch"); check("off", s.until(lambda: state() == "Off" and u.state()["state"] == "off")); sane("off"); r.shut = True; s.tap("switch"); check("connecting", s.until(lambda: state() == "Connecting...")); check("and why it takes so long", s.until(lambda: s.find("why"), 20), s.texts()); sane("why")
s.tap("server"); check("what was typed is still there", s.until(lambda: s.find("keys")) and shows(1).startswith(h.pub[:10]) and shows(2) == h.CAR, shows(1)); s.tap("back"); s.tap("forget"); check("forgetting asks once more", u.state()["complete"] and s.until(lambda: s.says("Tap again"))); s.tap("forget")
check("forgotten", s.until(lambda: state() == "Not set up yet") and not u.state()["complete"]); s.tap("key"); check("and shows the new key", s.until(lambda: s.find("keytext").property("text").replace(" ", "") == u.state()["key"]))
s.tap("back"); s.tap("files"); check("no stick", s.until(lambda: s.says("plug it in")), s.texts()); sane("stick-none"); key = h.run("wg", "genkey"); r.shut = False; h.know(h.run("wg", "pubkey", input=key))
conf = "[Interface]\nPrivateKey = %s\nAddress = 10.9.0.5/32\n[Peer]\nPublicKey = %s\nEndpoint = 127.0.0.1:%d\n" % (key, h.pub, r.port); u.stick("xc40.conf", conf); check("it comes by itself", s.until(lambda: s.says("xc40.conf"))); sane("stick"); s.place(True); sane("stick-half"); s.place(False); s.wait(0.3)
s.tap("file:0"); check("one tap, and a word about the file", s.until(lambda: s.says("delete the file")), s.texts()); sane("stick-done"); s.tap("ok"); check("connected from the file", s.until(lambda: state() == "Connected"), u.log())
u.stick("broken.conf", conf.replace("Endpoint", "End")); s.tap("files"); s.until(lambda: s.says("broken.conf")); s.tap("file:0"); check("over settings that are there it asks once more", s.until(lambda: s.says("Tap again")) and u.state()["complete"]); s.tap("file:0"); check("what is wrong with a file", s.until(lambda: s.says("no Endpoint")) and u.state()["state"] == "up", s.texts()); s.tap("back")
check("no warnings from the QML", not s.warnings, s.warnings[:6]); u.end(); h.end(); finish()
