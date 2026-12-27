/* net.h - the network permit, asked of the view (permit.c) */
#pragma once
#include "util/util.h"
void permit_enable(int on);
int permit_acquire(const char *host, char *why, u32 whycap);   /* 0: connect now */
void permit_release(void);
int permit_view(void);                                /* the screen is running (always so on a PC) */
int http_stopped(void);                               /* 1: give up waiting for it */
