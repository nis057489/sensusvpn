/* platform.h - what the service needs of the system it runs on */
#pragma once
#include "util/util.h"

/* Paths are UTF-8 with backslashes, as on the unit ("\\HDD3\\Qt\\..."). On a PC
 * the platform layer puts them under the --root folder. */
void pl_init(const char *root);
void *pl_alloc(u32 n);                                /* zeroed; NULL on failure */
void pl_free(void *p);
u32 pl_ticks(void);
void pl_sleep(u32 ms);
int pl_log_open(const char *path);                    /* 0 ok, -1: another process has it */
void pl_log(const char *fmt, ...);
void pl_now(u32 *days, u32 *seconds);                 /* days since 1 Jan year 0, seconds in the day (UTC) */
u32 pl_unix(void);                                    /* seconds since 1970, UTC */
void pl_random(u8 *buf, u32 n);

typedef void *pl_file;
pl_file pl_open(const char *path, int write);         /* write: create or truncate */
int pl_read(pl_file f, void *buf, u32 n);             /* bytes read, -1 on error */
int pl_write(pl_file f, const void *buf, u32 n);      /* 0 ok, -1 error */
int pl_seek(pl_file f, u32 pos);
u32 pl_size(pl_file f);
void pl_close(pl_file f);
int pl_exists(const char *path);
int pl_isdir(const char *path);
int pl_mkdirs(const char *path);
int pl_delete(const char *path);
int pl_rmtree(const char *path);
int pl_rename(const char *from, const char *to);
int pl_copy(const char *from, const char *to);
void *pl_read_all(const char *path, u32 *size, u32 max); /* terminated with a 0 byte */
int pl_write_all(const char *path, const void *data, u32 n);
typedef void (*pl_list_fn)(void *ctx, const char *name, int isdir);
int pl_list(const char *dir, pl_list_fn fn, void *ctx);

int pl_net_init(void);
int pl_connect(const char *host, u16 port, u32 timeout_ms, char *why, u32 whycap);   /* socket or -1; the timeout is for the name and
                                                       * for each address, all addresses together get twice that */
void pl_net_stop(int (*stopped)(void));               /* pl_connect gives up when this says so; 0: never */
int pl_allow_out(int on, u16 port, u16 port2);                          /* adds / takes back the firewall rules for UDP to these ports; 0 ok */
int pl_udp(const char *host, u16 port, u32 timeout_ms, int *err);      /* a UDP socket that talks to this one server; -1 with Winsock's number in *err */
int pl_udp_send(int s, const void *buf, u32 n);       /* 0, or Winsock's number */
int pl_net_blocked(void);                             /* 1 and clears if a connection was refused by the unit's firewall */
int pl_listen_loopback(u16 port);
int pl_accept(int ls, u32 timeout_ms);                /* socket, -1 error, -2 timeout */
int pl_send(int s, const void *buf, u32 n);           /* 0 ok, -1 error */
int pl_recv(int s, void *buf, u32 n, u32 timeout_ms); /* bytes, 0 closed, -1 error, -2 timeout */
int pl_wait(const int *socks, int n, u32 ms, u8 *ready);      /* until one of up to 60 has something to read; how many, with a 1 for each; -1 error */
void pl_no_wait(int s);                               /* pl_recv and pl_send_some never wait on it from now on */
int pl_send_some(int s, const void *buf, u32 n);      /* bytes, 0: it is full, -1 error */
void pl_closesock(int s);
int pl_thread(void (*fn)(void *), void *arg);
void pl_lock(void);
void pl_unlock(void);
void *pl_shared(const wchar_t *name, u32 size);
int pl_single_instance(void);                         /* 0 if another service already runs */
