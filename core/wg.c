/* wg.c - see wg.h. Curve25519 and ChaCha20-Poly1305 are BearSSL's. Names as in the paper, https://www.wireguard.com/papers/wireguard.pdf
 *
 * This side always makes the handshake. One that the server begins is not answered: the server only does that when it has
 * heard nothing for a while, and then this side begins one of its own (lost_ms). Of a server under attack that asks for a
 * cookie, nothing is taken: the next try comes in five seconds. */
#include "wg.h"
#include "blake2s.h"
#include "platform/platform.h"
#include <bearssl.h>

const wg_times WG_TIMES = { 120000, 180000, 5000, 25000, 10000, 15000 };
wg_count wg_counts;

#define WINDOW 1024u                                  /* packets that may overtake each other; a multiple of 32 */
typedef struct {
  int on;
  u8 out[32], in[32];
  u32 ours, theirs, born;
  u64 next, most;                                     /* the number of the next packet out; one more than the highest that came in */
  u32 seen[WINDOW / 32];
} session;

static session g_now, g_old;
static u8 g_key[32], g_pub[32], g_peer[32], g_psk[32], g_static[32], g_mac1[32], g_mac1_in[32];
static wg_calls g_do;
static wg_times g_t;
static struct { int on; u8 key[32], ck[32], h[32]; u32 id, at, wait; } g_hs;
static u32 g_tries, g_sent_at, g_unanswered, g_unreplied;      /* when the last packet went; since when data waits for a sign of life; since when a sign of life is owed */
static int g_running;

static u32 age(u32 t) { return pl_ticks() - t; }
static u32 now1(void) { return pl_ticks() | 1u; }      /* 0 is "not at all" */
static int past(u32 t, u32 ms) { return t && (int)(pl_ticks() - t) >= (int)ms; }
static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static int same(const u8 *a, const u8 *b, u32 n) { u8 d = 0; while (n--) d |= *a++ ^ *b++; return d == 0; }

/* ---- the parts of it --------------------------------------------------------------------------------- */

/* 0: the other key is no real one */
static int dh(u8 out[32], const u8 key[32], const u8 pub[32])
{
  u8 k[32], zero[32];
  int i;
  for (i = 0; i < 32; i++) k[i] = key[31 - i];        /* BearSSL wants it the other way round */
  memcpy(out, pub, 32);
  br_ec_c25519_m31.mul(out, 32, k, 32, BR_EC_curve25519);
  wipe_bytes(k, 32); memset(zero, 0, 32);
  return !same(out, zero, 32);
}

void wg_public(u8 pub[32], const u8 key[32]) { u8 nine[32]; memset(nine, 0, 32); nine[0] = 9; dh(pub, key, nine); }

/* in place; tag behind it. 0: not genuine */
static int seal(const u8 key[32], u64 n, u8 *p, u32 len, const u8 *ad, u32 adlen, int open)
{
  u8 iv[12], tag[16];
  memset(iv, 0, 4); wr32(iv + 4, (u32)n); wr32(iv + 8, (u32)(n >> 32));
  br_poly1305_ctmul_run(key, iv, p, len, ad, adlen, tag, br_chacha20_ct_run, !open);
  if (open) return same(tag, p + len, 16);
  memcpy(p + len, tag, 16);
  return 1;
}

static void hash2(u8 out[32], const void *a, u32 an, const void *b, u32 bn)
{
  b2s c;
  b2s_init(&c, 32, 0, 0); b2s_add(&c, a, an); b2s_add(&c, b, bn); b2s_end(&c, out);
}

static void mac(u8 out[16], const u8 key[32], const u8 *p, u32 n) { b2s c; b2s_init(&c, 16, key, 32); b2s_add(&c, p, n); b2s_end(&c, out); }

/* ---- the handshake ------------------------------------------------------------------------------------- */

static const char CONSTRUCTION[] = "Noise_IKpsk2_25519_ChaChaPoly_BLAKE2s", IDENTIFIER[] = "WireGuard v1 zx2c4 Jason@zx2c4.com";

static void begin(void)
{
  u8 m[148], *ck = g_hs.ck, *h = g_hs.h, k[32], s[32];
  u32 stamp = g_do.stamp(), jitter;
  memset(m, 0, sizeof m);
  g_hs.on = 0;
  hash2(ck, CONSTRUCTION, sizeof CONSTRUCTION - 1, 0, 0);
  hash2(h, ck, 32, IDENTIFIER, sizeof IDENTIFIER - 1);
  hash2(h, h, 32, g_peer, 32);
  pl_random(g_hs.key, 32); pl_random((u8 *)&g_hs.id, 4); pl_random((u8 *)&jitter, 4);
  m[0] = 1; wr32(m + 4, g_hs.id);
  wg_public(m + 8, g_hs.key);
  b2s_kdf(ck, 0, 0, ck, m + 8, 32); hash2(h, h, 32, m + 8, 32);
  if (!dh(s, g_hs.key, g_peer)) return;
  b2s_kdf(ck, k, 0, ck, s, 32);
  memcpy(m + 40, g_pub, 32); seal(k, 0, m + 40, 32, h, 32, 0); hash2(h, h, 32, m + 40, 48);
  b2s_kdf(ck, k, 0, ck, g_static, 32);
  /* TAI64N: 2^62 and the seconds, the highest byte first; the parts of a second stay 0 */
  m[88] = 0x40; m[92] = (u8)(stamp >> 24); m[93] = (u8)(stamp >> 16); m[94] = (u8)(stamp >> 8); m[95] = (u8)stamp;
  seal(k, 0, m + 88, 12, h, 32, 0); hash2(h, h, 32, m + 88, 28);
  mac(m + 116, g_mac1, m, 116);
  g_hs.on = 1; g_hs.at = pl_ticks(); g_hs.wait = g_t.retry_ms + jitter % 333u; g_tries++;
  wipe_bytes(k, 32); wipe_bytes(s, 32);
  g_do.udp(m, sizeof m);
}

static int keepalive(void) { return wg_send(0, 0); }

static void answered(u8 *m, u32 n)
{
  u8 ck[32], h[32], k[32], s[32], t[32], tag[16];
  if (n != 92 || !g_hs.on || rd32(m + 8) != g_hs.id) return;
  mac(tag, g_mac1_in, m, 60);
  if (!same(tag, m + 60, 16)) { wg_counts.refused++; return; }
  memcpy(ck, g_hs.ck, 32); memcpy(h, g_hs.h, 32);     /* what is false must not spoil the wait for the true one */
  b2s_kdf(ck, 0, 0, ck, m + 12, 32); hash2(h, h, 32, m + 12, 32);
  if (!dh(s, g_hs.key, m + 12)) return;
  b2s_kdf(ck, 0, 0, ck, s, 32);
  if (!dh(s, g_key, m + 12)) return;
  b2s_kdf(ck, 0, 0, ck, s, 32);
  b2s_kdf(ck, t, k, ck, g_psk, 32); hash2(h, h, 32, t, 32);
  if (!seal(k, 0, m + 44, 0, h, 32, 1)) { wg_counts.refused++; goto out; }
  g_old = g_now;
  memset(&g_now, 0, sizeof g_now);
  b2s_kdf(g_now.out, g_now.in, 0, ck, 0, 0);
  g_now.ours = g_hs.id; g_now.theirs = rd32(m + 4); g_now.born = pl_ticks(); g_now.on = 1;
  wipe_bytes(&g_hs, sizeof g_hs);
  g_tries = 0; g_unanswered = 0; wg_counts.handshakes++; wg_counts.handshake_at = pl_unix();
  keepalive();                                        /* until then the server must not use the new keys */
out:
  wipe_bytes(ck, 32); wipe_bytes(k, 32); wipe_bytes(s, 32); wipe_bytes(t, 32);
}

/* ---- what goes through ------------------------------------------------------------------------------------ */

static int alive(const session *s) { return s->on && age(s->born) < g_t.reject_ms; }

static void count(u32 *low, u32 *mb, u32 n) { *low += n; if (*low >= 1000000u) { *low -= 1000000u; ++*mb; } }

int wg_send(const u8 *p, u32 n)
{
  static u8 m[16 + WG_MTU + 32];
  u32 full = (n + 15) & ~15u;
  if (!alive(&g_now) || n > WG_MTU) return 0;
  memset(m, 0, 16);
  m[0] = 4; wr32(m + 4, g_now.theirs); wr32(m + 8, (u32)g_now.next); wr32(m + 12, (u32)(g_now.next >> 32));
  if (n) memcpy(m + 16, p, n);
  memset(m + 16 + n, 0, full - n);
  seal(g_now.out, g_now.next++, m + 16, full, 0, 0, 0);      /* 2^60 packets are out of reach within three minutes */
  g_sent_at = now1(); g_unreplied = 0;
  if (n && !g_unanswered) g_unanswered = now1();
  count(&wg_counts.out, &wg_counts.out_mb, full + 32);
  g_do.udp(m, full + 32);
  return 1;
}

/* Has this number been here already? Asked only of what is genuine. */
static int fresh(session *s, u64 n)
{
  u32 bit = (u32)n % WINDOW, i;
  if (n + WINDOW < s->most + 1) return 0;              /* too old to know */
  if (n >= s->most) {
    u64 gap = n + 1 - s->most;
    if (gap >= WINDOW) memset(s->seen, 0, sizeof s->seen);
    else for (i = 0; i < (u32)gap; i++) { u32 b = ((u32)s->most + i) % WINDOW; s->seen[b / 32] &= ~(1u << (b % 32)); }
    s->most = n + 1;
  } else if (s->seen[bit / 32] >> (bit % 32) & 1) return 0;
  s->seen[bit / 32] |= 1u << (bit % 32);
  return 1;
}

static void data(u8 *m, u32 n)
{
  u32 id = rd32(m + 4), len = n - 32, whole;
  session *s = id == g_now.ours && g_now.on ? &g_now : id == g_old.ours && g_old.on ? &g_old : 0;
  u64 number = (u64)rd32(m + 8) | (u64)rd32(m + 12) << 32;
  if (!s || !alive(s) || number >> 60) return;
  if (!seal(s->in, number, m + 16, len, 0, 0, 1) || !fresh(s, number)) { wg_counts.refused++; return; }
  g_unanswered = 0;
  count(&wg_counts.in, &wg_counts.in_mb, n);
  if (!len) return;
  if (!g_unreplied) g_unreplied = now1();
  whole = (u32)m[18] << 8 | m[19];
  if (len < 20 || m[16] >> 4 != 4 || whole < 20 || whole > len) return;      /* IPv4 only; the rest is padding */
  g_do.ip(m + 16, whole);
}

void wg_input(u8 *p, u32 n)
{
  if (!g_running || n < 32 || p[1] || p[2] || p[3]) return;
  if (p[0] == 2) answered(p, n);
  else if (p[0] == 4) data(p, n);
}

void wg_tick(void)
{
  if (!g_running) return;
  if (g_old.on && !alive(&g_old)) wipe_bytes(&g_old, sizeof g_old);
  if (g_now.on && !alive(&g_now)) wipe_bytes(&g_now, sizeof g_now);
  if (g_hs.on ? age(g_hs.at) >= g_hs.wait : !g_now.on || age(g_now.born) >= g_t.rekey_ms || past(g_unanswered, g_t.lost_ms)) begin();
  if (g_now.on && (past(g_sent_at, g_t.alive_ms) || past(g_unreplied, g_t.reply_ms))) keepalive();
}

void wg_kick(void) { if (g_running) { g_hs.on = 0; begin(); } }
int wg_up(void) { return g_running && alive(&g_now); }
u32 wg_tries(void) { return g_tries; }

void wg_start(const u8 key[32], const u8 peer[32], const u8 psk[32], const wg_calls *calls, const wg_times *t)
{
  wg_stop();
  memcpy(g_key, key, 32); memcpy(g_peer, peer, 32); memcpy(g_psk, psk, 32);
  g_do = *calls; g_t = *t;
  wg_public(g_pub, g_key);
  hash2(g_mac1, "mac1----", 8, g_peer, 32); hash2(g_mac1_in, "mac1----", 8, g_pub, 32);
  g_running = dh(g_static, g_key, g_peer);
}

void wg_stop(void)
{
  g_running = 0;
  wipe_bytes(&g_now, sizeof g_now); wipe_bytes(&g_old, sizeof g_old); wipe_bytes(&g_hs, sizeof g_hs);
  wipe_bytes(g_key, 32); wipe_bytes(g_psk, 32); wipe_bytes(g_static, 32);
  g_tries = g_sent_at = g_unanswered = g_unreplied = 0;
  memset(&wg_counts, 0, sizeof wg_counts);
}

/* ---- keys as people see them ----------------------------------------------------------------------------- */

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int b64_key(const char *t, u8 key[32])
{
  u32 n = st_len(t), i, j, acc = 0, bits = 0, o = 0;
  if (n == 44 && t[43] == '=') n = 43;
  if (n != 43) return 0;
  for (i = 0; i < 43; i++) {
    for (j = 0; j < 64 && B64[j] != t[i]; j++) {}
    if (j == 64) return 0;
    acc = acc << 6 | j; bits += 6;
    if (bits >= 8) { bits -= 8; key[o++] = (u8)(acc >> bits); }
  }
  return (acc & 3) == 0;                              /* the last letter has two bits to spare: many typing mistakes show there */
}

void b64_text(const u8 key[32], char out[45])
{
  u32 i, o = 0;
  for (i = 0; i < 33; i += 3) {
    u32 v = (u32)key[i] << 16 | (i + 1 < 32 ? (u32)key[i + 1] << 8 : 0) | (i + 2 < 32 ? key[i + 2] : 0);
    out[o++] = B64[v >> 18]; out[o++] = B64[v >> 12 & 63]; out[o++] = B64[v >> 6 & 63]; out[o++] = i + 2 < 32 ? B64[v & 63] : '=';
  }
  out[44] = 0;
}
