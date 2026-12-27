/* wg.h - the WireGuard protocol for one server, from the side that calls: https://www.wireguard.com/protocol/
 *
 * It knows nothing of sockets or threads: packets go in and out through these functions, all on one thread. */
#pragma once
#include "util/util.h"

#define WG_MTU 1280u                                  /* the largest packet inside */
#define WG_PACKET_MAX 1600u                           /* the largest outside that is taken */

typedef struct {
  u32 rekey_ms, reject_ms, retry_ms, alive_ms, reply_ms, lost_ms;
} wg_times;
extern const wg_times WG_TIMES;

typedef struct {
  void (*udp)(const u8 *p, u32 n);                    /* to the server */
  void (*ip)(const u8 *p, u32 n);                     /* came out of the tunnel */
  u32 (*stamp)(void);                                 /* seconds; each time more than the last, for ever */
} wg_calls;

void wg_public(u8 pub[32], const u8 key[32]);
void wg_start(const u8 key[32], const u8 peer[32], const u8 psk[32], const wg_calls *calls, const wg_times *t);
void wg_stop(void);                                   /* forgets all keys */
void wg_tick(void);                                   /* ten times a second or so */
void wg_input(u8 *p, u32 n);                          /* from the server; the memory is used */
int wg_send(const u8 *p, u32 n);                      /* an IP packet; 0: there is no tunnel now, it is lost */
int wg_up(void);
u32 wg_tries(void);                                   /* handshakes since the last one that was answered */
void wg_kick(void);                                   /* a new handshake now: the way there has changed */
typedef struct { u32 in, out, in_mb, out_mb, handshake_at, handshakes, refused; } wg_count;      /* bytes below a megabyte, and the megabytes; refused: packets that were not genuine */
extern wg_count wg_counts;

int b64_key(const char *text, u8 key[32]);            /* 44 letters, or 43 without the = at the end; 1: it is a key */
void b64_text(const u8 key[32], char out[45]);
