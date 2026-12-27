/* api.c - the service's address for the screen: HTTP on 127.0.0.1, JSON answers, one request for each connection.
 *
 *   GET  /api/state    everything the screen shows; the secret keys never
 *   GET  /api/log      the end of the service's log
 *   POST /api/on?on=1
 *   POST /api/server?server=<name or numbers>[:port]&peer=<its public key>
 *   POST /api/address?address=<the car's, in the tunnel>&dns=<a name server there, or nothing>
 *   POST /api/psk?psk=<preshared key, or nothing>
 *   GET  /api/files    the .conf files on the USB sticks
 *   POST /api/import?file=<one of them>
 *   POST /api/newkey, /api/forget */
#include "app.h"
#include "platform/platform.h"

/* the value of one parameter, decoded; 0 if it is not there */
static int query(const char *q, const char *key, char *out, u32 cap)
{
  u32 klen = st_len(key);
  out[0] = 0;
  while (q && *q) {
    if (st_starts(q, key) && q[klen] == '=') {
      u32 n = 0;
      for (q += klen + 1; *q && *q != '&' && n + 1 < cap; q++) {
        if (*q == '%' && st_hexval(q[1]) >= 0 && st_hexval(q[2]) >= 0) { out[n++] = (char)(st_hexval(q[1]) * 16 + st_hexval(q[2])); q += 2; }
        else out[n++] = *q == '+' ? ' ' : *q;
      }
      if (*q && *q != '&') {                           /* cut: not in the middle of a letter */
        while (n && ((u8)out[n - 1] & 0xC0) == 0x80) n--;
        if (n && ((u8)out[n - 1] & 0x80)) n--;
      }
      out[n] = 0;
      return 1;
    }
    while (*q && *q != '&') q++;
    if (*q) q++;
  }
  return 0;
}

static void result(st_buf *b, const char *error)
{
  if (!error) { sb_str(b, "{\"ok\":true}"); return; }
  sb_str(b, "{\"ok\":false,\"error\":"); sb_json(b, error); sb_str(b, "}");
}

static void log_json(st_buf *b)
{
  char p[340], *text;
  u32 n = 0, from;
  st_fmt(p, sizeof p, "%s\\vpn.log", g_data);
  text = pl_read_all(p, &n, 1u << 20);
  from = n > 6000 ? n - 6000 : 0;
  while (text && from && from < n && text[from - 1] != '\n') from++;
  sb_str(b, "{\"text\":"); sb_json(b, text ? text + from : ""); sb_str(b, "}");
  pl_free(text);
}

/* 1: b holds the answer */
static int get(const char *path, const char *q, st_buf *b)
{
  (void)q;
  if (st_eq(path, "/api/state")) vpn_state_json(b);
  else if (st_eq(path, "/api/log")) log_json(b);
  else if (st_eq(path, "/api/files")) vpn_files_json(b);
  else return 0;
  return 1;
}

static int g_quit;

/* 0: done, or why not; *known 0: no such address */
static const char *post(const char *path, const char *q, int *known)
{
  static char a[320], b[100];
  const char *e;
  *known = 1; a[0] = b[0] = 0;
  if (st_eq(path, "/api/on")) { query(q, "on", a, sizeof a); return vpn_on(st_eq(a, "1")); }
  if (st_eq(path, "/api/server")) { query(q, "server", a, sizeof a); query(q, "peer", b, sizeof b); return vpn_server(a, b); }
  if (st_eq(path, "/api/address")) { query(q, "address", a, sizeof a); query(q, "dns", b, sizeof b); return vpn_address(a, b); }
  if (st_eq(path, "/api/psk")) { query(q, "psk", b, sizeof b); e = vpn_psk(b); memset(b, 0, sizeof b); return e; }
  if (st_eq(path, "/api/import")) { query(q, "file", a, sizeof a); return vpn_import(a); }
  if (st_eq(path, "/api/newkey")) return vpn_new_key();
  if (st_eq(path, "/api/forget")) return vpn_forget();
  if (st_eq(path, "/api/quit")) {                      /* another version starts, after an update */
    query(q, "for", a, sizeof a);
    if (!a[0] || st_eq(a, ST_VERSION)) return "This version is the one that runs.";
    pl_log("making room for %s", a); g_quit = 1; return 0;
  }
  *known = 0;
  return "Unknown address.";
}

static void handle(int s)
{
  static char req[4096];
  char head[200], *path, *q, *end;
  u32 n = 0;
  st_buf out;
  int is_post, status = 200, known = 1;
  for (;;) {                                           /* up to the end of the headers; nothing here has a body */
    int r = pl_recv(s, req + n, (u32)(sizeof req - 1 - n), 5000);
    if (r <= 0) return;
    n += (u32)r;
    req[n] = 0;
    if (st_find(req, "\r\n\r\n")) break;
    if (n >= sizeof req - 1) return;
  }
  is_post = st_starts(req, "POST ");
  if (!is_post && !st_starts(req, "GET ")) return;
  path = req + (is_post ? 5 : 4);
  for (end = path; *end && *end != ' ' && *end != '\r' && *end != '\n'; end++) {}
  *end = 0;
  for (q = path; *q && *q != '?'; q++) {}
  if (*q) *q++ = 0;
  sb_init(&out);
  if (is_post) { const char *e = post(path, q, &known); result(&out, e); if (!known) status = 404; }
  else if (!get(path, q, &out)) { sb_free(&out); sb_init(&out); status = 404; result(&out, "There is nothing at that address."); }
  if (out.failed) { sb_free(&out); sb_init(&out); status = 500; result(&out, "Not enough memory."); }
  n = (u32)st_fmt(head, sizeof head, "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %u\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", status, status == 200 ? "OK" : "Error", out.len);
  if (pl_send(s, head, n) == 0 && out.len) pl_send(s, out.p, out.len);
  sb_free(&out);
  memset(req, 0, sizeof req);                          /* a password may have been in it */
}

/* The unit's update ends only the screen: the service of the version before goes on. 1: it was one, and it ends. */
int api_take_over(u16 port)
{
  char b[400], why[100];
  int s = pl_connect("127.0.0.1", port, 2000, why, sizeof why), n, got = 0;
  if (s < 0) return 0;
  n = st_fmt(b, sizeof b, "POST /api/quit?for=" ST_VERSION " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
  if (pl_send(s, b, (u32)n) == 0) while (got < (int)sizeof b - 1 && (n = pl_recv(s, b + got, (u32)(sizeof b - 1 - got), 2000)) > 0) got += n;
  pl_closesock(s);
  b[got] = 0;
  return st_find(b, "\"ok\":true") != 0;
}

int api_serve(u16 port)
{
  int ls = pl_listen_loopback(port);
  if (ls < 0) { pl_log("cannot listen on 127.0.0.1:%u", (u32)port); return -1; }
  pl_log("listening on 127.0.0.1:%u", (u32)port);
  for (;;) {
    int s = pl_accept(ls, 1000);
    if (s == -2) continue;
    if (s < 0) { pl_sleep(200); continue; }
    handle(s);
    pl_closesock(s);
    if (g_quit) return 0;
  }
}
