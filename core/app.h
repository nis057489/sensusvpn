/* app.h - the service of VPN Test: can an app on this unit carry a WireGuard tunnel? */
#pragma once
#include "util/util.h"
#include "link.h"

#define APP_ID "0x000000E0"
#define API_PORT 47149

extern char g_app[300], g_data[300];                  /* the app's folder and the one for its data, without a \ at the end */
extern link_block *g_link;

void probe_start(const char *test);                   /* test: the port on this PC that plays the servers, 0 on the unit */
void probe_state_json(st_buf *b);
const char *probe_go(void);                           /* 0: it begins, else why not */

int api_serve(u16 port);
int api_take_over(u16 port);                          /* 1: the service of another version ran, and ends */
