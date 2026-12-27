/* blake2s.h - BLAKE2s (RFC 7693), and the HMAC and the key derivation that WireGuard makes of it */
#pragma once
#include "util/util.h"
typedef struct { u32 h[8], t; u32 n, out; u8 b[64]; } b2s;
void b2s_init(b2s *c, u32 outlen, const u8 *key, u32 keylen);
void b2s_add(b2s *c, const void *data, u32 n);
void b2s_end(b2s *c, u8 *out);
void b2s_hmac(u8 out[32], const u8 key[32], const u8 *data, u32 n);
/* HKDF: up to three keys; those not wanted are 0 */
void b2s_kdf(u8 *a, u8 *b, u8 *c, const u8 ck[32], const u8 *data, u32 n);
void wipe_bytes(void *p, u32 n);                      /* is not optimised away */
