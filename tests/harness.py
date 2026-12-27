"""harness.py - the real service (the PC build) against Linux's own WireGuard.

Needs Linux with WireGuard, unshare, ip, nsenter and wg. It runs in network namespaces of its own and touches nothing of the PC's
network. The house is one namespace, the car another, and between them stands Road, which can lose, mix up and spoil packets."""
import http.client, json, os, random, select, shutil, socket, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HERE, "tests"))
failed = []

if __name__ != "__main__" and os.environ.get("VPN_ALONE") != "1":      # once more, in a network of its own
    os.environ["VPN_ALONE"] = "1"
    os.execvp("unshare", ["unshare", "-Urnpm", "--mount-proc", "--kill-child", "--fork", sys.executable] + sys.argv)


def check(name, ok, detail=""):
    if not ok: failed.append(name)
    print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % str(detail)[:900]), flush=True)


def finish():
    print("%d failed" % len(failed)); sys.stdout.flush(); os._exit(1 if failed else 0)


def sh(*a, **k):
    r = subprocess.run(a, capture_output=True, text=True, **k)
    if r.returncode and a[0] != "ping" and "ping" not in a: raise SystemExit("%s: %s" % (" ".join(a), r.stderr))
    return r.stdout.strip()


class House:
    ME, CAR, OUT = "10.9.0.1", "10.9.0.5", "192.0.2.2"
    def __init__(self):
        sh("ip", "link", "set", "lo", "up"); sh("ip", "link", "add", "car0", "type", "veth", "peer", "name", "home0")
        self.ns = subprocess.Popen(["unshare", "-n", "sleep", "600"]); mine = os.readlink("/proc/self/ns/net")
        while os.readlink("/proc/%d/ns/net" % self.ns.pid) == mine: time.sleep(0.02)
        sh("ip", "link", "set", "home0", "netns", str(self.ns.pid)); sh("ip", "addr", "add", "192.0.2.1/24", "dev", "car0"); sh("ip", "link", "set", "car0", "up")
        for c in ("ip link set lo up", "ip addr add 192.0.2.2/24 dev home0", "ip link set home0 up"): self.run(*c.split())
        self.key = sh("wg", "genkey"); self.pub = sh("wg", "pubkey", input=self.key); self.peers = ("", ""); self.up()
        self.web = subprocess.Popen(self.inside() + [sys.executable, os.path.join(HERE, "tests", "house.py"), self.ME]); time.sleep(0.5)

    def inside(self): return ["nsenter", "-t", str(self.ns.pid), "-n"]
    def run(self, *a, **k): return sh(*self.inside(), *a, **k)
    def up(self):
        self.run("ip", "link", "add", "wg0", "type", "wireguard"); self.run("ip", "addr", "add", self.ME + "/24", "dev", "wg0"); self.run("ip", "link", "set", "wg0", "up")
        self.run("wg", "set", "wg0", "listen-port", "51820", "private-key", "/dev/stdin", input=self.key)
        if self.peers[0]: self.know(*self.peers)
    def restart(self): self.run("ip", "link", "del", "wg0"); self.up()
    def know(self, car, psk=""):
        self.peers = (car, psk); self.run("wg", "set", "wg0", "peer", car, "allowed-ips", self.CAR + "/32", "preshared-key", "/dev/stdin", input=psk or "A" * 43 + "=")
    def show(self): return self.run("wg", "show", "wg0", "dump").splitlines()[-1].split("\t")
    def end(self): self.web.kill(); self.ns.kill()


class Road:
    """127.0.0.1:port -> the house"""
    def __init__(self, to=(House.OUT, 51820)):
        self.to, self.lose, self.twice, self.mix, self.spoil, self.again, self.shut, self.seen = to, 0, 0, 0, 0, 0, False, []
        self.a = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); self.a.bind(("127.0.0.1", 0)); self.port = self.a.getsockname()[1]
        self.old, self.held, self.rnd, self.car = [], [], random.Random(1), None
        for s in (self.a,): s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        self.move(); threading.Thread(target=self.work, daemon=True).start()

    def move(self): self.b = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); self.b.bind(("192.0.2.1", 0))       # another port: as after a change of network

    def pass_on(self, send, p):
        r = self.rnd.random
        if self.shut or r() < self.lose: return
        if r() < self.spoil: q = bytearray(p); q[self.rnd.randrange(len(q))] ^= 1 << self.rnd.randrange(8); send(bytes(q)); return
        if r() < self.mix: self.held.append((time.time() + 0.01, send, p)); return
        send(p)
        if r() < self.twice: send(p)
        if self.again:
            self.old.append((send, p)); self.old = self.old[-3000:]
            if r() < self.again: s, q = self.rnd.choice(self.old); s(q)

    def work(self):
        while True:
            b = self.b
            for s in select.select([self.a, b], [], [], 0.01)[0]:
                try: p, who = s.recvfrom(4000)
                except OSError: continue
                if s is self.a: self.car = who; self.seen.append((time.time(), p[0], len(p))); self.pass_on(lambda q, b=b: b.sendto(q, self.to), p)
                else: self.pass_on(lambda q, w=self.car: self.a.sendto(q, w), p)
            while self.held and self.held[0][0] < time.time(): _, send, p = self.held.pop(0); send(p)


def quoted(**k): return urllib.parse.urlencode(k)
def free():
    with socket.socket() as s: s.bind(("127.0.0.1", 0)); return s.getsockname()[1]


class Unit:
    def __init__(self, fast=True):
        self.root, self.fast = tempfile.mkdtemp(prefix="sensus-vpn-"), fast; base = os.path.join(self.root, "HDD3", "Qt", "0x000000E0")
        os.makedirs(os.path.join(base, "app")); self.data = os.path.join(base, "data"); self.port, self.proxy = free(), free(); self.start()

    def start(self):
        self.proc = subprocess.Popen([os.path.join(HERE, "build", "host", "vpnsvc.exe"), "--root", self.root, "--port", str(self.port), "--proxy", str(self.proxy)] + (["--fast"] if self.fast else []), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try: self.state(); break
            except OSError: time.sleep(0.05)

    def call(self, method, path):
        with urllib.request.urlopen(urllib.request.Request("http://127.0.0.1:%d/api/%s" % (self.port, path), method=method), timeout=20) as r: return json.loads(r.read())
    def state(self): return self.call("GET", "state")
    def post(self, path, **k): return self.call("POST", path + "?" + quoted(**k))
    def until(self, what, seconds=10):
        end = time.time() + seconds
        while True:
            s = self.state()
            if what(s) or time.time() > end: return s
            time.sleep(0.05)

    def set_up(self, house, server, psk=""):
        """as somebody would at the screen"""
        house.know(self.state()["key"], psk)
        r = [self.post("server", server=server, peer=house.pub), self.post("address", address=house.CAR + "/32", dns=""), self.post("psk", psk=psk), self.post("on", on=1)]
        if not all(x["ok"] for x in r): check("the settings are taken", False, r)

    def stick(self, name=None, text="", folder="UHP0"):
        """a USB stick with this file on it; without a name it is taken out"""
        d = os.path.join(self.root, folder); shutil.rmtree(d, ignore_errors=True)
        if name:
            os.makedirs(d)
            with open(os.path.join(d, name), "wb") as f: f.write(text if isinstance(text, bytes) else text.encode())

    def ask(self, path="/", body=None, host="10.9.0.1", port=8123, timeout=30):
        """through the door for apps, as another app would"""
        c = http.client.HTTPConnection("127.0.0.1", self.proxy, timeout=timeout); c.set_tunnel(host, port)
        try: c.request("POST" if body is not None else "GET", path, body); return c.getresponse().read()
        except OSError as e: return e
        finally: c.close()

    def log(self): return open(os.path.join(self.data, "vpn.log"), encoding="utf-8").read()
    def kill(self): self.proc.kill(); self.proc.wait()
    def end(self): self.kill(); shutil.rmtree(self.root, ignore_errors=True)
