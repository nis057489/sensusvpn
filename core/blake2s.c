/* blake2s.c - see blake2s.h. Messages here are short: the counter is 32 bits. */
#include "blake2s.h"

static const u32 IV[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
static const u8 SIGMA[10][16] = {
  { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, { 14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3 },
  { 11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4 }, { 7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8 },
  { 9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13 }, { 2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9 },
  { 12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11 }, { 13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10 },
  { 6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5 }, { 10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0 } };

void wipe_bytes(void *p, u32 n) { volatile u8 *q = p; while (n--) *q++ = 0; }

static u32 ror(u32 x, int n) { return x >> n | x << (32 - n); }

static void block(b2s *c, int last)
{
  u32 v[16], m[16];
  int i, r;
  for (i = 0; i < 16; i++) m[i] = (u32)c->b[4 * i] | (u32)c->b[4 * i + 1] << 8 | (u32)c->b[4 * i + 2] << 16 | (u32)c->b[4 * i + 3] << 24;
  for (i = 0; i < 8; i++) { v[i] = c->h[i]; v[i + 8] = IV[i]; }
  v[12] ^= c->t;
  if (last) v[14] = ~v[14];
#define G(a, b, c_, d, x, y) do { v[a] += v[b] + (x); v[d] = ror(v[d] ^ v[a], 16); v[c_] += v[d]; v[b] = ror(v[b] ^ v[c_], 12); \
                                  v[a] += v[b] + (y); v[d] = ror(v[d] ^ v[a], 8); v[c_] += v[d]; v[b] = ror(v[b] ^ v[c_], 7); } while (0)
  for (r = 0; r < 10; r++) {
    const u8 *s = SIGMA[r];
    G(0, 4, 8, 12, m[s[0]], m[s[1]]); G(1, 5, 9, 13, m[s[2]], m[s[3]]); G(2, 6, 10, 14, m[s[4]], m[s[5]]); G(3, 7, 11, 15, m[s[6]], m[s[7]]);
    G(0, 5, 10, 15, m[s[8]], m[s[9]]); G(1, 6, 11, 12, m[s[10]], m[s[11]]); G(2, 7, 8, 13, m[s[12]], m[s[13]]); G(3, 4, 9, 14, m[s[14]], m[s[15]]);
  }
#undef G
  for (i = 0; i < 8; i++) c->h[i] ^= v[i] ^ v[i + 8];
  wipe_bytes(m, sizeof m); wipe_bytes(v, sizeof v);
}

void b2s_init(b2s *c, u32 outlen, const u8 *key, u32 keylen)
{
  memset(c, 0, sizeof *c);
  memcpy(c->h, IV, sizeof IV);
  c->h[0] ^= 0x01010000u ^ keylen << 8 ^ outlen;
  c->out = outlen;
  if (keylen) { memcpy(c->b, key, keylen); c->n = 64; }
}

void b2s_add(b2s *c, const void *data, u32 n)
{
  const u8 *p = data;
  while (n) {
    u32 k;
    if (c->n == 64) { c->t += 64; block(c, 0); c->n = 0; }      /* only when more follows: the last one is special */
    k = 64 - c->n < n ? 64 - c->n : n;
    memcpy(c->b + c->n, p, k); c->n += k; p += k; n -= k;
  }
}

void b2s_end(b2s *c, u8 *out)
{
  u32 i;
  c->t += c->n;
  memset(c->b + c->n, 0, 64 - c->n);
  block(c, 1);
  for (i = 0; i < c->out; i++) out[i] = (u8)(c->h[i / 4] >> (8 * (i % 4)));
  wipe_bytes(c, sizeof *c);
}

void b2s_hmac(u8 out[32], const u8 key[32], const u8 *data, u32 n)
{
  b2s c;
  u8 pad[64], in[32];
  int i;
  memset(pad, 0x36, 64); for (i = 0; i < 32; i++) pad[i] ^= key[i];
  b2s_init(&c, 32, 0, 0); b2s_add(&c, pad, 64); b2s_add(&c, data, n); b2s_end(&c, in);
  memset(pad, 0x5c, 64); for (i = 0; i < 32; i++) pad[i] ^= key[i];
  b2s_init(&c, 32, 0, 0); b2s_add(&c, pad, 64); b2s_add(&c, in, 32); b2s_end(&c, out);
  wipe_bytes(pad, 64); wipe_bytes(in, 32);
}

void b2s_kdf(u8 *a, u8 *b, u8 *c, const u8 ck[32], const u8 *data, u32 n)
{
  u8 t0[32], t[33], one = 1;
  b2s_hmac(t0, ck, data, n);                          /* first of all: a may be ck */
  b2s_hmac(t, t0, &one, 1); memcpy(a, t, 32);
  if (b) { t[32] = 2; b2s_hmac(t, t0, t, 33); memcpy(b, t, 32); }
  if (c) { t[32] = 3; b2s_hmac(t, t0, t, 33); memcpy(c, t, 32); }
  wipe_bytes(t0, 32); wipe_bytes(t, 33);
}
