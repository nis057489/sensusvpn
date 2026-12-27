"""house.py - runs inside the house: a web server (8123) and a name server (53) on the house's address in the tunnel"""
import hashlib, http.server, socket, struct, sys, threading, time

ME = sys.argv[1] if len(sys.argv) > 1 else ""


class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def answer(self, b): self.send_response(200); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        p = self.path.strip("/")
        if p.startswith("big"): self.answer(big(int(p[3:])))
        elif p.startswith("slow"): time.sleep(float(p[4:])); self.answer(b"slow")
        else: self.answer(b"hello from home")
    def do_POST(self):
        h, left = hashlib.sha256(), int(self.headers["Content-Length"])
        while left: d = self.rfile.read(min(left, 65536)); h.update(d); left -= len(d)
        self.answer(h.hexdigest().encode())
    def log_message(self, *a): pass


def big(n): return b"".join(hashlib.sha256(b"%d" % i).digest() for i in range(n // 32 + 1))[:n]


def names():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((ME, 53))
    while True:
        q, who = s.recvfrom(600); known = b"\x04home\x03lan\x00" in q
        s.sendto(q[:2] + (b"\x81\x80" if known else b"\x81\x83") + struct.pack(">4H", 1, known, 0, 0) + q[12:] + (b"\xc0\x0c" + struct.pack(">HHIH", 1, 1, 60, 4) + socket.inet_aton(ME) if known else b""), who)


if __name__ == "__main__":
    threading.Thread(target=names, daemon=True).start()
    class Server(http.server.ThreadingHTTPServer):
        request_queue_size = 64
        def handle_error(self, *a): pass                 # an app that left in the middle
    Server((ME, 8123), Web).serve_forever()
