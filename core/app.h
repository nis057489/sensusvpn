/* app.h - the service of VPN: a WireGuard tunnel to the user's own server, for homebrew apps that ask for it */
#pragma once
#include "util/util.h"
#include "link.h"

#define APP_ID "0x000000E0"
#define API_PORT 47149
#define PROXY_PORT 47150                              /* what other apps use, see docs/for-apps.md */

extern char g_app[300], g_data[300];                  /* the app's folder and the one for its data, without a \ at the end */
extern link_block *g_link;

/* ---- tunnel.c ------------------------------------------------------------------------------------------ */
void vpn_start(int test, u16 proxy);                  /* test: a PC, where everything goes faster */
void vpn_state_json(st_buf *b);
/* 0: done, else why not */
const char *vpn_on(int on);
const char *vpn_server(const char *server, const char *peer);
const char *vpn_address(const char *address, const char *dns);
const char *vpn_psk(const char *psk);                 /* "" takes it away */
void vpn_files_json(st_buf *b);                       /* the .conf files on the USB sticks */
const char *vpn_import(const char *file);
const char *vpn_new_key(void);
const char *vpn_forget(void);                         /* everything, the key too */

/* ---- qr.c ---------------------------------------------------------------------------------------------- */
#define QR_SIZE 29
int qr_make(const char *text, u8 out[QR_SIZE][QR_SIZE]);      /* up to 53 letters; 1: dark */

int api_serve(u16 port);
int api_take_over(u16 port);                          /* 1: the service of another version ran, and ends */
