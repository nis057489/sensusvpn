/* unit_pc.c - what a PC does in place of firewall_ihu.c and route_ihu.c: nothing. */
#include "util/util.h"
#include "platform/platform.h"
#include "platform/win.h"

#ifndef ST_IHU
int pl_allow_out(int on, u16 port, u16 port2) { (void)on; (void)port; (void)port2; return 0; }      /* a PC's firewall is none of our business */
void bind_internet(int s, u32 target) { (void)s; (void)target; }
int add_host_route(u32 dest) { (void)dest; return -1; }
#endif
