/* probe.c - what a WireGuard tunnel needs, tried one after the other:
 *
 *   the unit's processor   how fast it encrypts packets, how long an agreement on keys takes (every two minutes)
 *   UDP                    does a packet get out and an answer back, and which permission does that take
 *   big packets            1452 bytes, as WireGuard sends them
 *   waiting                does an answer still come through after 25 s of silence (WireGuard's usual keepalive)
 *   lost packets           ten in a row
 *
 * The other side is a STUN server (RFC 8489): those are public, answer one small UDP packet with another, and anybody may
 * ask them. The answer has the address the question came from; only its port is looked at, and it is not logged. */
#include "app.h"
#include "platform/platform.h"
#include "net/net.h"
#include <bearssl.h>

enum { WAITS, RUNS, GOOD, UNCLEAR, BAD_ };
enum { SPEED, AGREE, UDP1, UDP2, BIG, SILENCE, LOSS, STEPS };
static const char *const TITLE[STEPS] = { "Encrypting", "Agreeing on keys", "UDP to a high port", "UDP to another server", "Big packets", "After 25 s of silence", "Lost packets" };
static struct { int state; char text[160]; } g_step[STEPS];
static const struct { const char *host; u16 port; } SERVER[2] = { { "stun.l.google.com", 19302 }, { "stun.cloudflare.com", 3478 } };
static const char *const WAY[3] = { "without any permission", "with a firewall rule", "with a firewall rule and the network permit" };
static int g_go, g_runs, g_done;
static u16 g_test;

int http_stopped(void) { return 0; }

static void set(int i, int state, const char *text)
{
  pl_lock();
  g_step[i].state = state; st_copy(g_step[i].text, sizeof g_step[i].text, text);
  pl_unlock();
  if (state != RUNS && state != WAITS) pl_log("%s: %s. %s", TITLE[i], state == GOOD ? "good" : state == BAD_ ? "BAD" : "unclear", text);
}

/* ---- the processor --------------------------------------------------------------------------- */

static void speed(void)
{
  static u8 packet[1424], key[32], nonce[12], tag[16];
  char text[160];
  u32 t0, ms, n = 0;
  set(SPEED, RUNS, "");
  pl_random(key, sizeof key);
  t0 = pl_ticks();
  do { u32 i; for (i = 0; i < 16; i++, n++) { memcpy(nonce + 4, &n, 4); br_poly1305_ctmul_run(key, nonce, packet, sizeof packet, 0, 0, tag, br_chacha20_ct_run, 1); } } while ((ms = pl_ticks() - t0) < 1500);
  n = n * (u32)sizeof packet / ms * 8;                 /* kbit/s */
  st_fmt(text, sizeof text, "%u.%u Mbit/s, with nothing else to do", n / 1000, n % 1000 / 100);
  set(SPEED, n > 8000 ? GOOD : n > 2000 ? UNCLEAR : BAD_, text);
}

static void agree(void)
{
  u8 point[32], secret[32];
  char text[160];
  u32 t0, ms;
  int i;
  set(AGREE, RUNS, "");
  memset(point, 0, sizeof point); point[0] = 9;
  pl_random(secret, sizeof secret);
  t0 = pl_ticks();
  for (i = 0; i < 4; i++) br_ec_c25519_m31.mul(point, 32, secret, 32, BR_EC_curve25519);
  ms = (pl_ticks() - t0) / 4;
  st_fmt(text, sizeof text, "%u ms for one step, there are five or so every two minutes", ms);
  set(AGREE, ms < 200 ? GOOD : ms < 800 ? UNCLEAR : BAD_, text);
}

/* ---- UDP ---------------------------------------------------------------------------------------- */

/* one question of so many bytes, sent up to three times. The milliseconds to the answer; -1 none, -2 not sent, with *err. *port: as the server saw it */
static int question(int s, u32 size, int tries, u32 *port, int *err)
{
  static u8 q[1500], a[1500];
  u32 t0, i, n;
  int r;
  memset(q, 0, sizeof q);
  q[1] = 1; q[2] = (u8)((size - 20) >> 8); q[3] = (u8)(size - 20);
  q[4] = 0x21; q[5] = 0x12; q[6] = 0xa4; q[7] = 0x42;
  pl_random(q + 8, 12);
  if (size > 24) { q[20] = 0x8f; q[21] = 0xff; q[22] = (u8)((size - 24) >> 8); q[23] = (u8)(size - 24); }      /* a field that servers have to pass over */
  while (tries--) {
    t0 = pl_ticks();
    if ((*err = pl_udp_send(s, q, size)) != 0) return -2;
    while (pl_ticks() - t0 < 1500) {
      r = pl_recv(s, a, sizeof a, 1500 - (pl_ticks() - t0));
      if (r == -1) { *err = 1; pl_sleep(50); continue; }      /* somebody says that nobody is there */
      if (r < 20 || a[0] != 1 || a[1] != 1) continue;
      for (i = 0; i < 12 && a[8 + i] == q[8 + i]; i++) {}
      if (i < 12) continue;                           /* the answer to one before */
      for (i = 20; i + 8 <= (u32)r; i += 4 + ((n + 3) & ~3u)) {
        n = (u32)a[i + 2] << 8 | a[i + 3];
        if (a[i] == 0 && a[i + 1] == 0x20) *port = ((u32)a[i + 6] << 8 | a[i + 7]) ^ 0x2112u;
      }
      return (int)(pl_ticks() - t0);
    }
  }
  return -1;
}

/* Each way after the other until an answer comes: what the least is that it takes. The socket, or -1 */
static int reach(int step, int server, int *way)
{
  const char *host = g_test ? "127.0.0.1" : SERVER[server].host;
  char text[160], why[100] = "";
  int w, s, ms, err = 0;
  u32 port = 0;
  set(step, RUNS, "");
  for (w = *way; w < 3; w++) {
    pl_allow_out(w > 0, SERVER[0].port, SERVER[1].port);
    if (w == 2 && permit_acquire(host, why, sizeof why)) break;
    s = pl_udp(host, g_test ? g_test : SERVER[server].port, 8000, &err);
    ms = s < 0 ? -2 : question(s, 20, 3, &port, &err);
    pl_log("%s, %s: %d, error %d", TITLE[step], WAY[w], ms, err);
    if (ms >= 0) {
      st_fmt(text, sizeof text, "Answered after %d ms, %s", ms, WAY[w]);
      set(step, GOOD, text); *way = w;
      return s;
    }
    if (s >= 0) pl_closesock(s);
  }
  if (w == 2 && why[0]) st_fmt(text, sizeof text, "No answer, and no network permit: %s", why);
  else st_fmt(text, sizeof text, err ? "No answer, error %d" : "No answer", err);
  set(step, BAD_, text);
  return -1;
}

static void all(void)
{
  char text[160];
  int s, s2, way = 0, way2 = 0, ms, err = 0, i, got = 0, most = 0;
  u32 before = 0, after = 0;
  speed(); agree();
  s = reach(UDP1, 0, &way);
  way2 = s < 0 ? 0 : way;
  s2 = reach(UDP2, 1, &way2);
  if (s < 0) { s = s2; s2 = -1; }
  if (s2 >= 0) pl_closesock(s2);
  if (s < 0) { for (i = BIG; i < STEPS; i++) set(i, UNCLEAR, "Not tried without UDP"); goto out; }

  set(BIG, RUNS, "");
  ms = question(s, 1452, 2, &before, &err);
  if (ms >= 0) set(BIG, GOOD, "1452 bytes got through");
  else { ms = question(s, 1312, 2, &before, &err); set(BIG, ms >= 0 ? GOOD : UNCLEAR, ms >= 0 ? "1312 bytes got through, 1452 did not" : "No answer. The server may not like them"); }

  set(LOSS, RUNS, "");
  for (i = 0; i < 10; i++) { ms = question(s, 20, 1, &before, &err); if (ms >= 0) { got++; if (ms > most) most = ms; } }
  st_fmt(text, sizeof text, "%d of 10 answered, the slowest after %d ms", got, most);
  set(LOSS, got >= 9 ? GOOD : got >= 6 ? UNCLEAR : BAD_, text);

  set(SILENCE, RUNS, "");
  pl_sleep(g_test ? 1000 : 25000);
  ms = question(s, 20, 1, &after, &err);
  set(SILENCE, ms >= 0 ? GOOD : BAD_, ms < 0 ? "No answer any more" : before == after ? "Still the same connection" : "Answered, but by a new way: WireGuard copes with that");
  pl_closesock(s);
out:
  permit_release();
  pl_allow_out(0, 0, 0);                              /* nothing stays open after the test */
}

/* ---- the thread ------------------------------------------------------------------------------------ */

static void worker(void *arg)
{
  u32 beat = 0, beat_at = pl_ticks(), before = pl_ticks(), told = 0;
  (void)arg;
  for (;;) {
    pl_sleep(200);
    /* Does the unit let the two programs go on while something else is on the screen? A tunnel needs at least this one. */
    if (pl_ticks() - before > 5000) pl_log("[alive] the service was stopped for %u s", (pl_ticks() - before) / 1000);
    if (LINK_LOAD(g_link->view_beat) != beat) {
      beat = LINK_LOAD(g_link->view_beat);
      if (told == 2) pl_log("[alive] the screen's program goes on after %u s", (pl_ticks() - beat_at) / 1000);
      beat_at = pl_ticks(); told = 1;
    } else if (told == 1 && pl_ticks() - beat_at > 5000) { told = 2; pl_log("[alive] the screen's program has stopped, the service goes on"); }
    if (g_go) { g_go = 0; all(); pl_lock(); g_runs = 0; g_done = 1; pl_unlock(); pl_log("the test is over"); beat_at = pl_ticks(); }
    before = pl_ticks();
  }
}

void probe_start(const char *test)
{
  u32 p = 0;
  if (test && st_parse_u32(test, &p)) g_test = (u16)p;
  pl_thread(worker, 0);
}

const char *probe_go(void)
{
  int i, busy;
  pl_lock();
  busy = g_runs;
  if (!busy) { g_runs = 1; g_done = 0; for (i = 0; i < STEPS; i++) { g_step[i].state = WAITS; g_step[i].text[0] = 0; } g_go = 1; }
  pl_unlock();
  return busy ? "It is running already." : 0;
}

void probe_state_json(st_buf *b)
{
  static const char *const STATE[] = { "waits", "runs", "good", "unclear", "bad" };
  int i;
  pl_lock();
  sb_fmt(b, "{\"version\":\"%s\",\"runs\":%s,\"done\":%s,\"steps\":[", ST_VERSION, g_runs ? "true" : "false", g_done ? "true" : "false");
  for (i = 0; i < STEPS; i++) {
    sb_str(b, i ? ",{\"title\":" : "{\"title\":"); sb_json(b, TITLE[i]);
    sb_fmt(b, ",\"state\":\"%s\",\"text\":", STATE[g_step[i].state]); sb_json(b, g_step[i].text); sb_str(b, "}");
  }
  sb_str(b, "]}");
  pl_unlock();
}
