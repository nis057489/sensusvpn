/* tunnel.c - the tunnel at work: the settings, the socket to the server, TCP/IP inside the tunnel (lwIP), and the door for
 * other apps: an HTTP proxy on 127.0.0.1 that knows CONNECT. One thread does all of it. Nobody can come in through the
 * tunnel: there is nothing here that listens, only a ping is answered.
 *
 * The unit's own traffic, CarPlay's and that of apps that do not ask for it go their own ways. */
#include "app.h"
#include "wg.h"
#include "blake2s.h"
#include "platform/platform.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/tcp.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/dns.h"
#include "lwip/timeouts.h"
#include "lwip/ip4.h"

#define DOORS 16                                      /* connections of apps at one time */
#define HOLD 4096u

/* ---- settings; changed under the lock, by the screen's thread ------------------------------------------------- */

typedef struct { int on; u8 key[32], peer[32], psk[32]; int has_key, has_peer, has_psk; char host[128], address[20], dns[20]; u16 port; } settings;
static settings g_set;
static u32 g_change = 1, g_stamp_saved;               /* grows with each change; the handshake's clock, on the disk */
static int g_test;
static u16 g_proxy;

static void save(void)
{
  st_buf b;
  char path[340], k[45];
  sb_init(&b);
  sb_fmt(&b, "{\"on\":%s,\"stamp\":%u,\"host\":", g_set.on ? "true" : "false", g_stamp_saved); sb_json(&b, g_set.host);
  sb_fmt(&b, ",\"port\":%u,\"address\":\"%s\",\"dns\":\"%s\"", (u32)g_set.port, g_set.address, g_set.dns);
  if (g_set.has_key) { b64_text(g_set.key, k); sb_fmt(&b, ",\"key\":\"%s\"", k); }
  if (g_set.has_peer) { b64_text(g_set.peer, k); sb_fmt(&b, ",\"peer\":\"%s\"", k); }
  if (g_set.has_psk) { b64_text(g_set.psk, k); sb_fmt(&b, ",\"psk\":\"%s\"", k); }
  sb_str(&b, "}\n");
  st_fmt(path, sizeof path, "%s\\vpn.json", g_data);
  if (b.failed || pl_write_all(path, b.p, b.len)) pl_log("the settings could not be saved");
  if (b.p) wipe_bytes(b.p, b.len);
  wipe_bytes(k, sizeof k);
  sb_free(&b);
}

static int dotted(const char *s, u32 *ip) { ip4_addr_t a; int dots = 0; const char *p; for (p = s; *p; p++) if (*p == '.') dots++; else if (!st_isdigit(*p)) return 0; if (dots != 3 || !ip4addr_aton(s, &a)) return 0; *ip = a.addr; return 1; }

static void load(void)
{
  char path[340], *t;
  u32 n = 0, ip;
  js_arena a;
  js_node *o;
  st_fmt(path, sizeof path, "%s\\vpn.json", g_data);
  t = pl_read_all(path, &n, 8192);
  if (!t) { st_cat(path, sizeof path, ".tmp"); t = pl_read_all(path, &n, 8192); }      /* the power went between the old and the new one */
  if (!t) return;
  if ((o = js_parse(t, n, &a)) != 0) {
    g_set.on = js_bool(o, "on", 0); g_stamp_saved = js_num(o, "stamp", 0);
    st_copy(g_set.host, sizeof g_set.host, js_str(o, "host", "")); g_set.port = (u16)js_num(o, "port", 51820);
    if (dotted(js_str(o, "address", ""), &ip)) st_copy(g_set.address, sizeof g_set.address, js_str(o, "address", ""));
    if (dotted(js_str(o, "dns", ""), &ip)) st_copy(g_set.dns, sizeof g_set.dns, js_str(o, "dns", ""));
    g_set.has_key = b64_key(js_str(o, "key", ""), g_set.key); g_set.has_peer = b64_key(js_str(o, "peer", ""), g_set.peer); g_set.has_psk = b64_key(js_str(o, "psk", ""), g_set.psk);
    if (!g_set.has_psk) memset(g_set.psk, 0, 32);
    js_free(&a);
  } else pl_log("vpn.json cannot be read: starting anew");
  wipe_bytes(t, n);
  pl_free(t);
}

static int complete(const settings *s) { return s->has_key && s->has_peer && s->host[0] && s->address[0]; }
static void changed(void) { save(); g_change++; }

static void make_key(void) { pl_random(g_set.key, 32); g_set.key[0] &= 248; g_set.key[31] = (u8)((g_set.key[31] & 127) | 64); g_set.has_key = 1; }

const char *vpn_on(int on)
{
  const char *e = 0;
  pl_lock();
  if (on && !complete(&g_set)) e = "Type in your server's details first.";
  else if (g_set.on != on) { g_set.on = on; changed(); }
  pl_unlock();
  if (!e) pl_log("switched %s", on ? "on" : "off");
  return e;
}

/* "name" or "name:port"; host has room for 128 */
static const char *read_server(const char *server, char *host, u32 *to)
{
  u32 n = 0, port;
  while (*server == ' ') server++;
  while (server[n] && server[n] != ':' && server[n] != ' ') {
    char c = st_lower(server[n]);
    if (n + 1 >= 128 || !(st_isdigit(c) || (c >= 'a' && c <= 'z') || c == '-' || c == '.' || c == '_')) return "The server's address is a name or numbers, such as my-house.duckdns.org or 203.0.113.5.";
    host[n++] = c;
  }
  host[n] = 0;
  if (!n) return "Type your server's address.";
  for (port = n; server[port] == ' '; port++) {}
  if (server[n] == ' ' && server[port]) return "The server's address has a space in it.";
  port = 51820;
  if (server[n] == ':') { char p[8]; st_copy(p, sizeof p, server + n + 1); if (!st_parse_u32(p, &port) || !port || port > 65535) return "The port after the : is a number, such as 51820."; }
  if (n > 6 && st_eq(host + n - 6, ".local")) return "The car cannot look up .local names.";
  *to = port;
  return 0;
}

const char *vpn_server(const char *server, const char *peer)
{
  char host[128];
  u32 port;
  u8 k[32], own[32];
  const char *e = read_server(server, host, &port);
  if (e) return e;
  if (!b64_key(peer, k)) return "The server's public key has a mistake: it has 44 letters, with = at the end. Capitals matter.";
  pl_lock();
  if (g_set.has_key) { wg_public(own, g_set.key); if (st_eq(peer, "") || !__builtin_memcmp(own, k, 32)) e = "This is the car's own key. Type the one of your server."; }
  if (!e) { st_copy(g_set.host, sizeof g_set.host, host); g_set.port = (u16)port; memcpy(g_set.peer, k, 32); g_set.has_peer = 1; changed(); }
  pl_unlock();
  return e;
}

/* a and d have room for 20 */
static const char *read_address(const char *address, const char *dns, char *a, char *d)
{
  u32 n = 0, ip, bits;
  while (address[n] && address[n] != '/' && n + 1 < 20) { a[n] = address[n]; n++; }
  a[n] = 0;
  if (!dotted(a, &ip) || !ip || (u8)ip == 127 || (u8)ip >= 224 || (address[n] && (address[n] != '/' || !st_parse_u32(address + n + 1, &bits) || bits > 32))) return "The car's address in the tunnel is four numbers, such as 10.0.0.5.";
  st_copy(d, 20, dns);
  if (d[0] && (!dotted(d, &ip) || !ip || !st_eq(d, dns))) return "The name server is four numbers, such as 10.0.0.1. It may stay empty.";
  return 0;
}

const char *vpn_address(const char *address, const char *dns)
{
  char a[20], d[20];
  const char *e = read_address(address, dns, a, d);
  if (e) return e;
  pl_lock();
  st_copy(g_set.address, sizeof g_set.address, a); st_copy(g_set.dns, sizeof g_set.dns, d); changed();
  pl_unlock();
  return 0;
}

const char *vpn_psk(const char *psk)
{
  u8 k[32];
  memset(k, 0, 32);
  if (psk[0] && !b64_key(psk, k)) return "The preshared key has a mistake: it has 44 letters, with = at the end. Capitals matter.";
  pl_lock();
  memcpy(g_set.psk, k, 32); g_set.has_psk = psk[0] != 0; changed();
  pl_unlock();
  wipe_bytes(k, 32);
  return 0;
}

const char *vpn_new_key(void) { pl_lock(); make_key(); g_set.on = 0; changed(); pl_unlock(); pl_log("a new key for the car"); return 0; }

const char *vpn_forget(void) { pl_lock(); wipe_bytes(&g_set, sizeof g_set); g_set.port = 51820; make_key(); changed(); pl_unlock(); pl_log("everything forgotten, a new key"); return 0; }

/* ---- a file as WireGuard's own programs write it, from a USB stick --------------------------------------------- */

/* the next word of a list with commas; 0 at the end */
static int word(const char **p, char *out, u32 cap)
{
  u32 n = 0;
  while (**p == ',' || **p == ' ' || **p == '\t') (*p)++;
  if (!**p) return 0;
  for (; **p && **p != ',' && **p != ' ' && **p != '\t'; (*p)++) if (n + 1 < cap) out[n++] = **p;
  out[n] = 0;
  return 1;
}

/* The whole of it is read before anything is changed. text is terminated, and changed. */
static const char *import_text(char *text)
{
  static settings s;
  char w[200], address[20] = "", dns[20] = "", none[20];
  const char *e = 0, *v;
  char *line = text, *p, *q;
  int peer = 0, more = 0, part = 0, six = 0;            /* part: 1 [Interface], 2 [Peer], 3 another one */
  u32 port = 51820, ip;
  u8 own[32];
  memset(&s, 0, sizeof s);
  if ((u8)text[0] == 0xEF && (u8)text[1] == 0xBB && (u8)text[2] == 0xBF) line += 3;
  while (*line && !e) {
    char *next = line;
    while (*next && *next != '\n') next++;
    if (*next) *next++ = 0;
    for (p = line; *p && *p != '#' && *p != '\r'; p++) {}
    *p = 0;
    while (p > line && (p[-1] == ' ' || p[-1] == '\t')) *--p = 0;
    while (*line == ' ' || *line == '\t') line++;
    if (st_ieq(line, "[Interface]")) part = 1;
    else if (st_ieq(line, "[Peer]")) { part = 2; if (peer++) more = 1; }
    else if (*line == '[') part = 3;
    for (q = line; *q && *q != '='; q++) {}
    if (*q) {
      v = q + 1;
      while (q > line && (q[-1] == ' ' || q[-1] == '\t')) q--;
      *q = 0;
      while (*v == ' ' || *v == '\t') v++;
      if (part == 1 && st_ieq(line, "PrivateKey")) { s.has_key = b64_key(v, s.key); if (!s.has_key) e = "The PrivateKey in the file has a mistake."; }
      else if (part == 1 && st_ieq(line, "Address")) while (!address[0] && !e && word(&v, w, sizeof w)) { if (st_find(w, ":")) six = 1; else e = read_address(w, "", address, none); }
      else if (part == 1 && st_ieq(line, "DNS")) { while (!dns[0] && word(&v, w, sizeof w)) if (dotted(w, &ip) && ip) st_copy(dns, sizeof dns, w); }      /* there may be names too, to search in */
      else if (part == 2 && !more && st_ieq(line, "PublicKey")) { s.has_peer = b64_key(v, s.peer); if (!s.has_peer) e = "The PublicKey in the file has a mistake."; }
      else if (part == 2 && !more && st_ieq(line, "PresharedKey")) { s.has_psk = b64_key(v, s.psk); if (!s.has_psk) e = "The PresharedKey in the file has a mistake."; }
      else if (part == 2 && !more && st_ieq(line, "Endpoint")) e = v[0] == '[' ? "The server in the file has an IPv6 address. This app only knows IPv4 and names." : read_server(v, s.host, &port);
    }
    line = next;
  }
  if (e) {}
  else if (more) e = "The file has more than one [Peer]. This app connects to one server.";
  else if (!s.has_key) e = "The file has no PrivateKey. It is not a WireGuard file for a device like this.";
  else if (!s.has_peer) e = "The file has no PublicKey of a server.";
  else if (!s.host[0]) e = "The file has no Endpoint, the server's address.";
  else if (!address[0]) e = six ? "The file only has an IPv6 address for the car. This app needs an IPv4 one." : "The file has no Address for the car.";
  else { wg_public(own, s.key); if (!__builtin_memcmp(own, s.peer, 32)) e = "The two keys in the file belong together. The server's own key must be another."; }
  if (!e) {
    s.key[0] &= 248; s.key[31] = (u8)((s.key[31] & 127) | 64);
    st_copy(s.address, sizeof s.address, address); st_copy(s.dns, sizeof s.dns, dns); s.port = (u16)port; s.on = 1;
    pl_lock(); g_set = s; changed(); pl_unlock();
    pl_log("settings taken from a file");
  }
  wipe_bytes(&s, sizeof s);
  return e;
}

typedef struct { st_buf *b; const char *stick, *want; int n, found; } looking;

static void on_file(void *ctx, const char *name, int isdir)
{
  looking *l = ctx;
  char full[300];
  u32 n = st_len(name);
  if (isdir || n < 6 || !st_ieq(name + n - 5, ".conf") || name[0] == '.' || n + st_len(l->stick) + 2 > sizeof full) return;
  st_fmt(full, sizeof full, "%s\\%s", l->stick, name);
  if (l->want) { if (st_eq(full, l->want)) l->found = 1; return; }
  if (l->n >= 12) return;
  sb_str(l->b, l->n++ ? ",{\"file\":" : "{\"file\":"); sb_json(l->b, full); sb_str(l->b, ",\"name\":"); sb_json(l->b, name); sb_str(l->b, "}");
}

static void on_stick(void *ctx, const char *name, int isdir)
{
  looking *l = ctx;
  char dir[80];
  if (!isdir || !st_starts(name, "UH") || st_len(name) > 60) return;      /* that is what the unit calls them */
  st_fmt(dir, sizeof dir, "\\%s", name);
  l->stick = name;
  pl_list(dir, on_file, l);
}

void vpn_files_json(st_buf *b)
{
  looking l = { b, 0, 0, 0, 0 };
  sb_str(b, "{\"files\":["); pl_list("", on_stick, &l); sb_str(b, "]}");
}

/* file: as in the list. Nothing else can be read this way. */
const char *vpn_import(const char *file)
{
  looking l = { 0, 0, file, 0, 0 };
  char path[320], *t;
  const char *e;
  u32 n = 0;
  pl_list("", on_stick, &l);
  if (!l.found) return "The file is not there any more. Is the stick in?";
  st_fmt(path, sizeof path, "\\%s", file);
  t = pl_read_all(path, &n, 16384);
  if (!t) return "The file cannot be read, or it is too large.";
  e = import_text(t);
  wipe_bytes(t, n);
  pl_free(t);
  return e;
}

/* ---- the tunnel's socket --------------------------------------------------------------------------------------- */

static enum { OFF, LOOKING, KNOCKING, UP } g_state;
static char g_why[160];                               /* what is wrong, for the screen */
static int g_udp = -1;
static u32 g_open_at, g_tries_at_open, g_wait_until, g_last_stamp;
static struct netif g_net;

static void why(const char *text) { pl_lock(); if (!st_eq(g_why, text)) { st_copy(g_why, sizeof g_why, text); if (text[0]) pl_log("%s", text); } pl_unlock(); }

/* The server only takes a handshake whose time is later than that of all before, also of those before a restart. The unit's clock may be
 * wrong when it starts, so the time on the disk is always ahead of what has been used, and counts from there if the clock is behind. */
static u32 stamp(void)
{
  u32 t = pl_unix();
  if (!g_last_stamp && t < g_stamp_saved) t = g_stamp_saved;
  if (t <= g_last_stamp) t = g_last_stamp + 1;
  g_last_stamp = t;
  if (t >= g_stamp_saved) { pl_lock(); g_stamp_saved = t + 3600; save(); pl_unlock(); }
  return t;
}

static void udp_out(const u8 *p, u32 n) { if (g_udp >= 0) { int e = pl_udp_send(g_udp, p, n); if (e && e != 10035) { static u32 told; if (told != g_open_at) { told = g_open_at; pl_log("the connection to the server is gone, error %d", e); } g_wait_until = 0; g_tries_at_open = 0x80000000u; } } }

static void ip_in(const u8 *p, u32 n)
{
  struct pbuf *b = pbuf_alloc(PBUF_RAW, (u16_t)n, PBUF_RAM);
  if (!b) return;                                     /* TCP sends it again */
  pbuf_take(b, p, (u16_t)n);
  if (g_net.input(b, &g_net) != ERR_OK) pbuf_free(b);
}

static err_t ip_out(struct netif *n, struct pbuf *p, const ip4_addr_t *to)
{
  static u8 b[WG_MTU];
  (void)n; (void)to;
  if (p->tot_len > sizeof b) return ERR_BUF;
  pbuf_copy_partial(p, b, p->tot_len, 0);
  return wg_send(b, p->tot_len) ? ERR_OK : ERR_RTE;
}

static err_t net_init(struct netif *n) { n->name[0] = 'w'; n->name[1] = 'g'; n->mtu = WG_MTU; n->output = ip_out; return ERR_OK; }

static void close_socket(void) { if (g_udp >= 0) pl_closesock(g_udp); g_udp = -1; }

/* The way to the server, looked up anew each time: the car changes from Wi-Fi to the phone, and a home's address changes too */
static void open_socket(const settings *s)
{
  int e = 0, r;
  close_socket();
  g_state = LOOKING;
  r = pl_allow_out(1, s->port, 0);
  if (r) pl_log("the firewall rule was refused: %x", (u32)r);
  g_udp = pl_udp(s->host, s->port, 6000, &e);
  g_open_at = pl_ticks() | 1u;
  if (g_udp < 0) {
    why(e == 11001 || e == 11004 ? "There is no server of this name, or the car is offline." : e == 10013 ? "The unit does not let the app go online." : "The car is offline.");
    pl_log("no way to the server, error %d", e);
    g_wait_until = (pl_ticks() + (g_test ? 500u : 10000u)) | 1u;
    return;
  }
  g_wait_until = 0; g_state = KNOCKING;
  g_tries_at_open = wg_tries();
}

/* ---- the door for other apps ---------------------------------------------------------------------------------------- */

enum { FREE, ASKS, LOOKS_UP, CALLS, OPEN, SAYS };
typedef struct {
  int state, sock, eof, fin, gone;                    /* the app has ended its side; the other side has; the connection inside is gone */
  u32 since, n, held, held_at;                        /* n: letters of the question, or of the answer that is still to go to the app */
  struct tcp_pcb *pcb;
  struct pbuf *in;                                    /* on the way to the app */
  u16 port;
  char text[600];                                     /* the question, then the answer */
  u8 hold[HOLD];                                      /* on the way out */
} door;
static door g_door[DOORS];
static u32 g_opened;

static void set_free(door *d)
{
  if (d->pcb) { tcp_arg(d->pcb, 0); tcp_recv(d->pcb, 0); tcp_err(d->pcb, 0); tcp_sent(d->pcb, 0); if (d->eof && d->fin && !d->held) { if (tcp_close(d->pcb) != ERR_OK) tcp_abort(d->pcb); } else tcp_abort(d->pcb); }
  if (d->in) pbuf_free(d->in);
  if (d->sock >= 0) pl_closesock(d->sock);
  wipe_bytes(d->hold, sizeof d->hold);
  memset(d, 0, sizeof *d);
  d->sock = -1;
}

static void refuse(door *d, int status, const char *text)
{
  if (d->pcb) { tcp_arg(d->pcb, 0); tcp_err(d->pcb, 0); tcp_recv(d->pcb, 0); tcp_abort(d->pcb); d->pcb = 0; }
  d->n = (u32)st_fmt(d->text, sizeof d->text, "HTTP/1.1 %d %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", status, text);
  d->state = SAYS; d->since = pl_ticks();
}

static void on_err(void *arg, err_t e) { door *d = arg; (void)e; if (d) { d->pcb = 0; d->gone = 1; } }

static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t e)
{
  door *d = arg;
  (void)pcb; (void)e;
  if (!d) { if (p) pbuf_free(p); return ERR_OK; }
  if (!p) d->fin = 1;
  else if (d->in) pbuf_cat(d->in, p);
  else d->in = p;
  return ERR_OK;
}

static err_t on_connected(void *arg, struct tcp_pcb *pcb, err_t e)
{
  door *d = arg;
  (void)pcb; (void)e;
  if (d) { d->state = OPEN; d->n = (u32)st_fmt(d->text, sizeof d->text, "HTTP/1.1 200 Connected\r\n\r\n"); }
  return ERR_OK;
}

static void call(door *d, const ip_addr_t *to)
{
  if (ip4_addr1(to) == 127 || ip4_addr1(to) >= 224 || !to->addr || to->addr == g_net.ip_addr.addr) { refuse(d, 403, "Not an address in the tunnel"); return; }
  d->pcb = tcp_new();
  if (!d->pcb) { refuse(d, 503, "Too many connections"); return; }
  tcp_arg(d->pcb, d); tcp_recv(d->pcb, on_recv); tcp_err(d->pcb, on_err); tcp_nagle_disable(d->pcb);
  ip_set_option(d->pcb, SOF_KEEPALIVE);
  d->state = CALLS; d->since = pl_ticks();
  if (tcp_connect(d->pcb, to, d->port, on_connected) != ERR_OK) refuse(d, 503, "No tunnel");
}

/* The answer of the name server. The door may belong to somebody else by now: the number says whether it still waits for this one. */
static void on_name(const char *name, const ip_addr_t *ip, void *arg)
{
  u32 a = (u32)(uintptr_t)arg;
  door *d = &g_door[a % DOORS];
  (void)name;
  if (d->state != LOOKS_UP || d->held_at != a) return;
  d->held_at = 0;
  if (ip) call(d, ip); else refuse(d, 502, "Name not found");
}

/* "CONNECT host:port HTTP/1.1" and lines that nobody reads */
static void question(door *d)
{
  char host[200];
  u32 i, n = 0, port;
  char num[8];
  ip_addr_t ip;
  err_t e;
  static u32 count;
  if (!st_starts(d->text, "CONNECT ")) { refuse(d, 405, "Only CONNECT"); return; }
  for (i = 8; d->text[i] && d->text[i] != ':' && d->text[i] != ' ' && n + 1 < sizeof host; i++) host[n++] = d->text[i];
  host[n] = 0;
  if (!n || d->text[i] != ':') { refuse(d, 400, "No address"); return; }
  for (n = 0, i++; st_isdigit(d->text[i]) && n + 1 < sizeof num; i++) num[n++] = d->text[i];
  num[n] = 0;
  if (!st_parse_u32(num, &port) || !port || port > 65535 || d->text[i] != ' ') { refuse(d, 400, "No port"); return; }
  if (g_state != UP) { refuse(d, 503, g_state == OFF ? "The VPN is off" : "The VPN is not connected"); return; }
  d->port = (u16)port;
  if (dotted(host, &ip.addr)) { call(d, &ip); return; }
  if (ip_addr_isany(dns_getserver(0))) { refuse(d, 502, "No name server is set in the VPN app"); return; }
  count = (count + 1) & 0xffffffu;
  d->state = LOOKS_UP; d->since = pl_ticks(); d->held_at = count * DOORS + (u32)(d - g_door);
  e = dns_gethostbyname(host, &ip, on_name, (void *)(uintptr_t)d->held_at);
  if (e == ERR_OK) { d->held_at = 0; call(d, &ip); }
  else if (e != ERR_INPROGRESS) { d->held_at = 0; refuse(d, 502, "Name not found"); }
}

static void read_app(door *d)
{
  int r;
  if (d->state == ASKS) {
    r = pl_recv(d->sock, d->text + d->n, (u32)(sizeof d->text - 1 - d->n), 0);
    if (r == -2) return;
    if (r <= 0) { set_free(d); return; }
    d->n += (u32)r; d->text[d->n] = 0;
    if (st_find(d->text, "\r\n\r\n")) { d->n = 0; question(d); }      /* what an app sends before the answer is lost: it has to wait for it */
    else if (d->n >= sizeof d->text - 1) { d->n = 0; refuse(d, 431, "Too long"); }
    return;
  }
  r = pl_recv(d->sock, d->hold, HOLD, 0);
  if (r == -2) return;
  if (r > 0 && d->state == OPEN) d->held = (u32)r;
  else if (r == 0 && d->state == OPEN) { d->eof = 1; d->since = pl_ticks(); }
  else if (r <= 0) set_free(d);
}

static int wants_read(const door *d) { return d->state == ASKS || (d->state == OPEN && !d->held && !d->eof) || d->state == CALLS || d->state == LOOKS_UP; }

/* one step further with everything that waits; 1: something still waits for the app */
static int serve(door *d)
{
  u32 t = pl_ticks() - d->since;
  int r;
  if (d->state == FREE) return 0;
  if (d->state == ASKS) { if (t > 10000) set_free(d); return 0; }
  if ((d->state == CALLS && d->gone) || ((d->state == CALLS || d->state == LOOKS_UP) && t > (g_test ? 4000u : 15000u))) { d->held_at = 0; refuse(d, 504, d->gone ? "Refused at the other end" : "No answer from there"); }
  if (d->state == CALLS || d->state == LOOKS_UP) return 0;
  if (d->n) {                                          /* the answer comes first */
    r = pl_send_some(d->sock, d->text, d->n);
    if (r < 0 || (d->state == SAYS && t > 5000)) { set_free(d); return 0; }
    d->n -= (u32)r;
    if (d->n) { __builtin_memmove(d->text, d->text + r, d->n); return 1; }
    if (d->state == SAYS) { set_free(d); return 0; }
  }
  if (d->state != OPEN) return 0;
  while (d->in) {
    u32 len = d->in->len;
    if (len) {
      r = pl_send_some(d->sock, d->in->payload, len);
      if (r < 0) { set_free(d); return 0; }
      if (!r) return 1;
      if (d->pcb) tcp_recved(d->pcb, (u16_t)r);
      d->in = pbuf_free_header(d->in, (u16_t)r);
    } else d->in = pbuf_free_header(d->in, 0);
    if (!len && d->in && !d->in->len) { struct pbuf *next = pbuf_dechain(d->in); pbuf_free(d->in); d->in = next; }
  }
  if (d->gone || d->fin) { set_free(d); return 0; }   /* all of it is with the app */
  if (d->held && d->pcb && tcp_sndbuf(d->pcb) >= d->held && tcp_write(d->pcb, d->hold, (u16_t)d->held, TCP_WRITE_FLAG_COPY) == ERR_OK) { d->held = 0; tcp_output(d->pcb); if (d->eof) tcp_shutdown(d->pcb, 0, 1); }
  else if (d->eof == 1 && !d->held && d->pcb) { d->eof = 2; tcp_shutdown(d->pcb, 0, 1); }
  if (d->eof && t > 30000) set_free(d);
  return 0;
}

static void come_in(int ls)
{
  int s = pl_accept(ls, 0), i;
  if (s < 0) return;
  for (i = 0; i < DOORS && g_door[i].state != FREE; i++) {}
  if (i == DOORS) { pl_closesock(s); return; }
  pl_no_wait(s);
  g_door[i].sock = s; g_door[i].state = ASKS; g_door[i].since = pl_ticks(); g_opened++;
}

/* ---- the thread ----------------------------------------------------------------------------------------------------- */

void vpn_assert(const char *what) { pl_log("lwIP: %s", what); }
u32 vpn_random(void) { u32 r; pl_random((u8 *)&r, 4); return r; }
u32_t sys_now(void) { return pl_ticks(); }

static void take_settings(settings *s)
{
  static const wg_calls CALLS_ = { udp_out, ip_in, stamp };
  static const wg_times FAST = { 3000, 8000, 700, 2000, 800, 2000 };
  ip_addr_t a, mask, gw;
  int i;
  pl_lock(); *s = g_set; pl_unlock();
  for (i = 0; i < DOORS; i++) if (g_door[i].state != FREE) set_free(&g_door[i]);
  wg_stop(); close_socket(); why("");
  netif_set_down(&g_net);
  if (!s->on || !complete(s)) { g_state = OFF; pl_allow_out(0, 0, 0); return; }
  dotted(s->address, &a.addr); mask.addr = 0; gw.addr = 0;      /* everything that is asked for goes into the tunnel */
  netif_set_addr(&g_net, &a, &mask, &gw);
  netif_set_up(&g_net); netif_set_link_up(&g_net);
  if (!s->dns[0]) a.addr = 0; else dotted(s->dns, &a.addr);
  dns_setserver(0, &a);
  wg_start(s->key, s->peer, s->psk, &CALLS_, g_test ? &FAST : &WG_TIMES);
  open_socket(s);
}

/* Does the unit let both programs go on while something else is on the screen? For the log. */
static void watch_screen(void)
{
  static u32 beat, beat_at, before, told;
  u32 now = pl_ticks();
  if (before && now - before > 20000) pl_log("[alive] the service was stopped for %u s", (now - before) / 1000);
  before = now;
  if (LINK_LOAD(g_link->view_beat) != beat) {
    beat = LINK_LOAD(g_link->view_beat);
    if (told == 2) pl_log("[alive] the screen's program goes on after %u s", (now - beat_at) / 1000);
    beat_at = now; told = 1;
  } else if (told == 1 && now - beat_at > 5000) { told = 2; pl_log("[alive] the screen's program has stopped, the service goes on, the tunnel is %s", g_state == UP ? "up" : g_state == OFF ? "off" : "not up"); }
}

static void tile(void)
{
  static int last = -1;
  int up = g_state == UP;
  u32 seq;
  if (up == last) return;
  last = up;
  seq = g_link->tile_seq | 1;
  LINK_STORE(g_link->tile_seq, seq);
  st_copy(g_link->tile_text, sizeof g_link->tile_text, up ? "Connected" : "");
  LINK_STORE(g_link->tile_seq, seq + 1);
}

static void worker(void *arg)
{
  static u8 packet[WG_PACKET_MAX];
  static settings s;
  u32 done = 0, up_at = 0;
  int ls = -1, i, busy = 0;
  u32 ls_at = 0;
  (void)arg;
  lwip_init();
  { ip_addr_t none; none.addr = 0; netif_add(&g_net, &none, &none, &none, 0, net_init, ip4_input); netif_set_default(&g_net); }
  for (i = 0; i < DOORS; i++) g_door[i].sock = -1;
  for (;;) {
    int socks[DOORS + 2], who[DOORS + 2], n = 0, open = 0;
    u8 ready[DOORS + 2];
    if (done != __atomic_load_n(&g_change, __ATOMIC_ACQUIRE)) { done = __atomic_load_n(&g_change, __ATOMIC_ACQUIRE); take_settings(&s); up_at = 0; }
    if (ls < 0 && (!ls_at || pl_ticks() - ls_at > 1000)) { ls = pl_listen_loopback(g_proxy); ls_at = pl_ticks() | 1u; if (ls >= 0) pl_log("the door for apps is open"); }
    if (ls >= 0) { socks[n] = ls; who[n++] = -1; }
    if (g_udp >= 0) { socks[n] = g_udp; who[n++] = -2; }
    for (i = 0; i < DOORS; i++) { if (g_door[i].state != FREE) open = 1; if (wants_read(&g_door[i])) { socks[n] = g_door[i].sock; who[n++] = i; } }
    memset(ready, 0, sizeof ready);
    if (!n) pl_sleep(200); else if (pl_wait(socks, n, busy ? 5 : open ? 50 : 200, ready) < 0) pl_sleep(20);
    for (i = 0; i < n; i++) {
      if (!ready[i]) continue;
      if (who[i] == -1) come_in(ls);
      else if (who[i] == -2) { int k, r; for (k = 0; k < 64 && g_udp >= 0; k++) { r = pl_recv(g_udp, packet, sizeof packet, 0); if (r <= 0) break; wg_input(packet, (u32)r); } }
      else if (wants_read(&g_door[who[i]])) read_app(&g_door[who[i]]);
    }
    if (g_state != OFF) {
      wg_tick();
      /* After a few handshakes without an answer the way there is made anew */
      if (g_udp < 0 ? g_wait_until && (int)(pl_ticks() - g_wait_until) >= 0 : g_tries_at_open == 0x80000000u ? pl_ticks() - g_open_at > (g_test ? 500u : 3000u) : wg_tries() >= g_tries_at_open + 3 && wg_tries() >= 3) {
        if (g_udp >= 0 && g_tries_at_open != 0x80000000u && !wg_up()) why("The server does not answer. Is its address right, and does it have the car's key?");
        open_socket(&s);
        if (g_udp >= 0) { wg_kick(); g_tries_at_open = wg_tries(); }
      }
      if (wg_up() && g_udp >= 0) {
        if (g_state != UP) { g_state = UP; up_at = pl_ticks(); why(""); pl_log("the tunnel is up"); }
      } else if (g_state == UP) { g_state = KNOCKING; pl_log("the tunnel is down after %u s", (pl_ticks() - up_at) / 1000); }
      sys_check_timeouts();
    }
    for (i = busy = 0; i < DOORS; i++) busy |= serve(&g_door[i]);
    tile(); watch_screen();
  }
}

void vpn_start(int test, u16 proxy)
{
  g_test = test; g_proxy = proxy; g_set.port = 51820;
  load();
  if (!g_set.has_key) { make_key(); save(); pl_log("a new key for the car"); }
  pl_thread(worker, 0);
}

void vpn_state_json(st_buf *b)
{
  static const char *const STATE[] = { "off", "looking", "knocking", "up" };
  static u8 qr[QR_SIZE][QR_SIZE];
  settings s;
  u8 pub[32];
  char k[45];
  u32 now = pl_unix(), x, y;
  pl_lock();
  s = g_set;
  sb_fmt(b, "{\"version\":\"%s\",\"on\":%s,\"complete\":%s,\"state\":\"%s\",\"why\":", ST_VERSION, s.on ? "true" : "false", complete(&s) ? "true" : "false", STATE[g_state]);
  sb_json(b, g_why);
  wg_public(pub, s.key); b64_text(pub, k);
  sb_fmt(b, ",\"key\":\"%s\",\"server\":", k); sb_json(b, s.host);
  sb_fmt(b, ",\"port\":%u,\"address\":\"%s\",\"dns\":\"%s\",\"psk\":%s,\"peer\":\"", (u32)s.port, s.address, s.dns, s.has_psk ? "true" : "false");
  if (s.has_peer) { char p[45]; b64_text(s.peer, p); sb_str(b, p); }
  sb_fmt(b, "\",\"in\":%u,\"in_mb\":%u,\"out\":%u,\"out_mb\":%u,\"ago\":%d,\"handshakes\":%u,\"refused\":%u,\"opened\":%u,\"qr\":[", wg_counts.in, wg_counts.in_mb, wg_counts.out, wg_counts.out_mb,
         wg_counts.handshake_at ? (int)(now - wg_counts.handshake_at) : -1, wg_counts.handshakes, wg_counts.refused, g_opened);
  if (qr_make(k, qr)) for (y = 0; y < QR_SIZE; y++) { char row[QR_SIZE + 1]; for (x = 0; x < QR_SIZE; x++) row[x] = qr[y][x] ? '1' : '0'; row[QR_SIZE] = 0; sb_fmt(b, y ? ",\"%s\"" : "\"%s\"", row); }
  sb_str(b, "]}");
  pl_unlock();
  wipe_bytes(&s, sizeof s);
}
