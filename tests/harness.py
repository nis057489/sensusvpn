"""harness.py - the real service (the PC build) in front of a stand-in for the two STUN servers"""
import json, os, shutil, socket, struct, subprocess, sys, tempfile, threading, time, urllib.request

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HERE, "tests"))
failed = []


def check(name, ok, detail=""):
    if not ok: failed.append(name)
    print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % str(detail)[:900]), flush=True)


class Stun:
    """answers as RFC 8489 says; how="silent" nothing, "small" no packet above 600 bytes, "lossy" every second one, "moved" another port each time, "wrong" to another question"""
    def __init__(self, how=""):
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); self.s.bind(("127.0.0.1", 0)); self.port = self.s.getsockname()[1]
        self.how, self.sizes, self.bad = how, [], []
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while True:
            q, who = self.s.recvfrom(4000); self.sizes.append(len(q))
            kind, n, cookie = struct.unpack(">HHI", q[:8])
            if kind != 1 or n != len(q) - 20 or n % 4 or cookie != 0x2112A442 or (n and struct.unpack(">HH", q[20:24])[1] != n - 4): self.bad.append(q[:24])
            if self.how == "silent" or (self.how == "small" and len(q) > 600) or (self.how == "lossy" and len(self.sizes) % 2 == 0): continue
            port = who[1] + (len(self.sizes) if self.how == "moved" else 0); ident = b"x" * 12 if self.how == "wrong" else q[8:20]
            body = struct.pack(">HH", 0x8022, 5) + b"stand\0\0\0" + struct.pack(">HHBBHI", 0x20, 8, 0, 1, port & 0xFFFF ^ 0x2112, 0x7F000001 ^ 0x2112A442)
            self.s.sendto(struct.pack(">HHI", 0x101, len(body), 0x2112A442) + ident + body, who)


class Unit:
    def __init__(self, stun):
        self.root = tempfile.mkdtemp(prefix="sensus-vpn-"); base = os.path.join(self.root, "HDD3", "Qt", "0x000000E0")
        os.makedirs(os.path.join(base, "app")); self.data = os.path.join(base, "data")
        with socket.socket() as s: s.bind(("127.0.0.1", 0)); self.port = s.getsockname()[1]
        self.proc = subprocess.Popen([os.path.join(HERE, "build", "host", "vpnsvc.exe"), "--root", self.root, "--port", str(self.port), "--server", str(stun.port)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try: self.call("GET", "state"); break
            except OSError: time.sleep(0.05)

    def call(self, method, path):
        with urllib.request.urlopen(urllib.request.Request("http://127.0.0.1:%d/api/%s" % (self.port, path), method=method), timeout=20) as r: return json.loads(r.read())

    def result(self):
        end = time.time() + 50
        while time.time() < end and not self.call("GET", "state")["done"]: time.sleep(0.1)
        return {s["title"]: (s["state"], s["text"]) for s in self.call("GET", "state")["steps"]}

    def log(self): return open(os.path.join(self.data, "vpn.log"), encoding="utf-8").read()
    def end(self): self.proc.kill(); self.proc.wait(); shutil.rmtree(self.root, ignore_errors=True)
