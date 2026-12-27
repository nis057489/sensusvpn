#!/usr/bin/env python3
"""The service against real WireGuard.  python tests/test_vpn.py [name of a test ...]

New keys come every 3 s here, not every 2 minutes, but in the test "unhurried"."""
import base64, hashlib, json, os, socket, sys, threading, time

from harness import House, Road, Unit, check, finish, free
from house import big

TESTS = {}
def test(f): TESTS[f.__name__] = f; return f


def ready(**k):
    h, r, u = House(), Road(), Unit(**k); u.set_up(h, "127.0.0.1:%d" % r.port); s = u.until(lambda s: s["state"] == "up"); check("connected", s["state"] == "up", (s, u.log())); return h, r, u
def raw(u, text, wait=6):
    with socket.create_connection(("127.0.0.1", u.proxy), timeout=wait) as c:
        c.sendall(text); b = b""
        try:
            while b"\r\n\r\n" not in b: d = c.recv(1000); b += d; assert d
        except (AssertionError, OSError): pass
        return b.split(b"\r\n")[0].decode()
def connect(u, to, wait=6): return raw(u, b"CONNECT " + to + b" HTTP/1.1\r\n\r\n", wait)


@test
def settings():
    h, r, u = House(), Road(), Unit(); s = u.state(); k = s["key"]
    check("it starts off, with a key of its own", s["state"] == "off" and not s["complete"] and len(base64.b64decode(k)) == 32, s); check("it cannot be switched on yet", not u.post("on", on=1)["ok"])
    for a, p, word in (("", h.pub, "Type your server"), ("http://x", h.pub, "port"), ("a b/c", h.pub, "space"), ("x:99999", h.pub, "port"), ("nas.local", h.pub, ".local"), ("ho/me", h.pub, "name or numbers"), ("home.example", h.pub[:-2] + "=", "44 letters"), ("home.example", "", "44 letters"), ("home.example", k, "own key")):
        x = u.post("server", server=a, peer=p); check("refused: %s %s" % (a[:14], word), not x["ok"] and word in x["error"], x)
    for a, d in (("", ""), ("10.0.0", ""), ("10.0.0.300", ""), ("fd00::1", ""), ("127.0.0.1", ""), ("10.0.0.5/33", ""), ("10.0.0.5", "dns.home")): x = u.post("address", address=a, dns=d); check("refused: address %s %s" % (a, d), not x["ok"], x)
    check("refused: a wrong preshared key", not u.post("psk", psk="abc")["ok"]); check("nothing of it was kept", not u.state()["complete"] and u.state()["server"] == "")
    import numpy, zxingcpp
    q = numpy.kron(numpy.pad(1 - numpy.array([[int(c) for c in row] for row in s["qr"]], dtype=numpy.uint8), 4, constant_values=1) * 255, numpy.ones((8, 8), dtype=numpy.uint8))
    got = zxingcpp.read_barcodes(q); check("a scanner reads the key from the picture", [g.text for g in got] == [k], got)
    u.set_up(h, "127.0.0.1:%d" % r.port); u.until(lambda s: s["state"] == "up"); u.kill(); u.start(); s = u.until(lambda s: s["state"] == "up")
    check("after a restart it connects by itself, with the same key", s["state"] == "up" and s["key"] == k, s); disk = json.load(open(os.path.join(u.data, "vpn.json")))
    said = u.log() + json.dumps(s); check("no secret in the log or the answers", disk["key"] not in said and h.key not in said); check("no address or key in the log", not [w for w in ("127.0.0.1:%d" % r.port, h.CAR, h.ME, h.pub, k) if w in u.log()], u.log())
    u.post("newkey"); s = u.state(); check("a new key: off, until the server knows it", s["key"] != k and s["state"] == "off" or not s["on"], s)
    u.post("forget"); time.sleep(0.3); s = u.state(); d = open(os.path.join(u.data, "vpn.json")).read(); check("everything forgotten", not s["complete"] and not s["on"] and disk["key"] not in d and h.pub not in d, (s, d)); u.end(); h.end()


@test
def from_stick():
    h, r, u = House(), Road(), Unit(); key = h.run("wg", "genkey"); pub = h.run("wg", "pubkey", input=key); psk = h.run("wg", "genpsk"); own = u.state()["key"]
    good = "[Interface]\nPrivateKey = %s\nAddress = fd00::5/64, 10.9.0.5/24\nDNS = fd00::1, 10.9.0.1, home.lan\nMTU = 1420\n\n[Peer]\n# home\nPublicKey = %s\nPresharedKey=%s\nAllowedIPs = 0.0.0.0/0, ::/0\nEndpoint = 127.0.0.1:%d  # the road\nPersistentKeepalive = 25\n" % (key, h.pub, psk, r.port)
    check("without a stick there is no file", u.call("GET", "files") == {"files": []}); u.stick("photo.jpg", "x"); check("other files are left alone", u.call("GET", "files") == {"files": []})
    drop = lambda *w: "\n".join(l for l in good.split("\n") if not l.startswith(w))
    for what, text, word in (("empty", "", "PrivateKey"), ("something else", b"\x89PNG\0\xff" * 90, "PrivateKey"), ("a server's file", drop("Endpoint"), "Endpoint"), ("no key", drop("PrivateKey"), "PrivateKey"), ("no peer key", drop("PublicKey"), "PublicKey"), ("no address", drop("Address"), "Address"), ("only IPv6", good.replace(", 10.9.0.5/24", ""), "IPv4"),
                             ("IPv6 server", good.replace("127.0.0.1", "[fd00::1]"), "IPv6"), ("a broken key", good.replace(key, key[:-3]), "PrivateKey"), ("a broken preshared key", good.replace(psk, "abc"), "PresharedKey"), ("two servers", good + "\n[Peer]\nPublicKey = %s\n" % pub, "more than one"), ("the car's own key", good.replace(h.pub, pub), "belong together"), ("too large", good + "#" * 20000, "too large")):
        u.stick("a.conf", text); x = u.post("import", file="UHP0\\a.conf"); check("refused: " + what, not x["ok"] and word in x["error"], x)
    s = u.state(); check("nothing was changed by any of them", s["key"] == own and not s["complete"] and not s["on"], s)
    for f in ("", "UHP0\\..\\HDD3\\x.conf", "HDD3\\Qt\\0x000000E0\\data\\vpn.json", "UHP0\\none.conf"): check("no other file can be read: " + f, not u.post("import", file=f)["ok"])
    h.know(pub, psk); name = "Zuhause & \u00fc.CONF"; u.stick(name, "\ufeff" + good.replace("\n", "\r\n").replace("PrivateKey", "privatekey")); g = u.call("GET", "files")["files"]; check("a file with an odd name, as Windows writes it", [x["name"] for x in g] == [name], g)
    x = u.post("import", file=g[0]["file"]); s = u.until(lambda s: s["state"] == "up"); check("one tap, and it is connected", x["ok"] and s["state"] == "up" and s["key"] == pub and s["psk"] and s["address"] == "10.9.0.5" and s["dns"] == "10.9.0.1" and u.ask() == b"hello from home", (x, s))
    check("no key or name in the log", not [w for w in (key, psk, pub, "Zuhause", "127.0.0.1:%d" % r.port) if w in u.log()], u.log()); u.stick(); check("the stick is out: said so", "stick" in u.post("import", file=g[0]["file"])["error"]); u.kill(); u.start(); s = u.until(lambda s: s["state"] == "up"); check("it is kept without the stick", s["state"] == "up", s); u.end(); h.end()


@test
def traffic():
    h, r, u = ready(); check("a page", u.ask() == b"hello from home"); b = big(8_000_000); t = time.time()
    check("8 MB down, right to the letter", u.ask("/big8000000") == b); check("8 MB up", u.ask("/", b) == hashlib.sha256(b).hexdigest().encode()); print("     %.1f s, %d handshakes meanwhile" % (time.time() - t, u.state()["handshakes"]))
    got = []; ts = [threading.Thread(target=lambda: got.append(u.ask("/big300000") == b[:300000])) for _ in range(14)]; [x.start() for x in ts]; [x.join() for x in ts]; check("fourteen at once", got == [True] * 14, got)
    check("many one after another", all(u.ask() == b"hello from home" for _ in range(200))); check("the house can ping the car", " 0% packet loss" in h.run("ping", "-c", "3", "-i", "0.2", "-W", "2", h.CAR)); check("big pings", " 0% packet loss" in h.run("ping", "-c", "3", "-i", "0.2", "-s", "1200", "-W", "2", h.CAR))
    s = u.state(); check("it is counted", s["in_mb"] + s["in"] / 1e6 > 8 and s["out_mb"] + s["out"] / 1e6 > 8 and s["refused"] == 0, s); u.end(); h.end()


@test
def bad_road():
    h, r, u = ready(); b = big(1_500_000)
    for name, k in (("3 of 100 packets lost", dict(lose=0.03)), ("mixed up", dict(mix=0.2)), ("some twice, old ones again", dict(twice=0.1, again=0.1)), ("some spoiled", dict(spoil=0.02))):
        for a, v in dict(dict(lose=0, mix=0, twice=0, again=0, spoil=0), **k).items(): setattr(r, a, v)
        n = u.state()["refused"]; check(name + ": down", u.ask("/big1500000", timeout=40) == b, u.log()[-500:]); check(name + ": up", u.ask("/", b[:400000], timeout=40) == hashlib.sha256(b[:400000]).hexdigest().encode())
        if "again" in k or "spoil" in k: check(name + ": noticed", u.state()["refused"] > n, u.state())
    u.end(); h.end()


@test
def new_keys():
    h, r, u = ready(); bad, n = [], u.state()["handshakes"]; end = time.time() + 14
    while time.time() < end:
        if u.ask() != b"hello from home": bad.append(time.time())
        time.sleep(0.03)
    s = u.state(); check("new keys again and again, and nothing is lost", not bad and s["handshakes"] - n >= 3, (len(bad), s)); r.move(); time.sleep(0.2); check("the car's address changes: it goes on", u.ask(timeout=8) == b"hello from home"); u.end(); h.end()


@test
def comes_back():
    h, r, u = ready(); r.shut = True; s = u.until(lambda s: s["state"] != "up", 25); check("no way to the server: said so", s["state"] == "knocking", s); check("apps are told", connect(u, b"10.9.0.1:8123") == "HTTP/1.1 503 The VPN is not connected")
    s = u.until(lambda s: s["why"], 25); check("and why, perhaps", "does not answer" in s["why"], s); r.shut = False; s = u.until(lambda s: s["state"] == "up", 15); check("it comes back by itself", s["state"] == "up" and s["why"] == "" and u.ask() == b"hello from home", s)
    h.restart(); ok = False; end = time.time() + 25
    while time.time() < end and not ok: ok = u.ask(timeout=3) == b"hello from home"
    check("the server starts anew", ok, (u.state(), u.log()[-500:])); u.post("on", on=0); s = u.until(lambda s: s["state"] == "off"); check("switched off", s["state"] == "off" and connect(u, b"10.9.0.1:8123") == "HTTP/1.1 503 The VPN is off", s)
    n = len(r.seen); time.sleep(3); check("then nothing is sent", len(r.seen) == n); u.end(); h.end()


@test
def clock():
    h, r, u = ready(); u.kill(); p = os.path.join(u.data, "vpn.json"); d = json.load(open(p)); check("the time on the disk is ahead of the one that was used", d["stamp"] > time.time() + 3000, d["stamp"])
    d["stamp"] += 86400; json.dump(d, open(p, "w")); u.start(); s = u.until(lambda s: s["state"] == "up"); check("a unit whose clock is a day behind connects", s["state"] == "up", s); u.kill(); u.start(); s = u.until(lambda s: s["state"] == "up"); check("and once more", s["state"] == "up", s); u.end(); h.end()


@test
def wrong_keys():
    h, r, u = House(), Road(), Unit(); psk = base64.b64encode(os.urandom(32)).decode(); u.set_up(h, "127.0.0.1:%d" % r.port, psk); s = u.until(lambda s: s["state"] == "up"); check("with a preshared key", s["state"] == "up" and s["psk"] and psk not in json.dumps(s) + u.log(), s)
    u.post("psk", psk=base64.b64encode(os.urandom(32)).decode()); s = u.until(lambda s: s["why"], 20); check("a wrong preshared key: no tunnel", s["state"] != "up" and s["why"], s); u.post("psk", psk=psk); s = u.until(lambda s: s["state"] == "up"); check("the right one again", s["state"] == "up", s)
    u.post("server", server="127.0.0.1:%d" % r.port, peer=base64.b64encode(os.urandom(31) + b"\x01").decode()); s = u.until(lambda s: s["why"], 20); check("not the server's key: no tunnel", s["state"] != "up" and "key" in s["why"], s)
    u.post("server", server="nobody.invalid", peer=h.pub); s = u.until(lambda s: "name" in s["why"] or "offline" in s["why"], 20); check("a name that does not exist", "name" in s["why"] or "offline" in s["why"], s); u.end(); h.end()


@test
def door():
    h, r, u = ready()
    for q, want in ((b"GET / HTTP/1.1\r\n\r\n", "405"), (b"CONNECT home HTTP/1.1\r\n\r\n", "400"), (b"CONNECT 10.9.0.1:0 HTTP/1.1\r\n\r\n", "400"), (b"CONNECT 10.9.0.1:70000 HTTP/1.1\r\n\r\n", "400"), (b"CONNECT 127.0.0.1:80 HTTP/1.1\r\n\r\n", "403"), (b"CONNECT 10.9.0.5:80 HTTP/1.1\r\n\r\n", "403"),
                    (b"CONNECT home.lan:80 HTTP/1.1\r\n\r\n", "502"), (b"CONNECT " + b"x" * 900, "431"), (b"CONNECT 10.9.0.1:1 HTTP/1.1\r\n\r\n", "504"), (b"CONNECT 10.9.0.77:80 HTTP/1.1\r\n\r\n", "50")): x = raw(u, q, 12); check("%s: %s" % (q[:34].decode().strip(), want), x.startswith("HTTP/1.1 " + want), x)
    cs = [socket.create_connection(("127.0.0.1", u.proxy)) for _ in range(30)]; time.sleep(0.5); [c.close() for c in cs]; time.sleep(0.5); check("thirty that say nothing do no harm", u.ask() == b"hello from home")
    for _ in range(20):
        c = socket.create_connection(("127.0.0.1", u.proxy)); c.sendall(b"CONNECT 10.9.0.1:8123 HTTP/1.1\r\n\r\n"); c.recv(100); c.sendall(b"GET /big3000000 HTTP/1.1\r\nHost: x\r\n\r\n"); c.recv(1000); c.close()
    time.sleep(0.5); check("nor apps that leave in the middle", u.ask("/big100000") == big(100000)); check("a slow answer", u.ask("/slow3") == b"slow")
    u.post("address", address=h.CAR, dns=h.ME); time.sleep(0.6); u.until(lambda s: s["state"] == "up"); check("a name of the network at home", u.ask(host="home.lan") == b"hello from home"); check("one that it does not have", "502" in connect(u, b"other.lan:80", 12)); u.end(); h.end()


@test
def unhurried():
    h, r, u = ready(fast=False); check("a page", u.ask() == b"hello from home"); t = time.time(); r.seen.clear(); time.sleep(52); idle = [x for x in r.seen if x[0] - t < 52]
    check("a parked car sends only a sign of life now and then", 1 <= len(idle) <= 6 and all(x[2] <= 148 for x in idle), idle); check("and is still there", " 0% packet loss" in h.run("ping", "-c", "1", "-W", "3", h.CAR) and u.ask() == b"hello from home"); u.end(); h.end()


want = sys.argv[1:]
for name, f in TESTS.items():
    if not want or name in want: f()
finish()
