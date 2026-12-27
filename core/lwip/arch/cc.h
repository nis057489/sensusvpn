/* cc.h - what lwIP needs to know of the compiler and the system */
#pragma once
#include <stdint.h>
#include <stddef.h>
#define LWIP_NO_CTYPE_H 1
#define LWIP_NO_LIMITS_H 1
#define LWIP_NO_UNISTD_H 1
#define LWIP_NO_INTTYPES_H 1
#define X8_F "x"
#define U16_F "u"
#define S16_F "d"
#define X16_F "x"
#define U32_F "u"
#define S32_F "d"
#define X32_F "x"
#define SZT_F "u"
#ifdef ST_IHU
#define INT_MAX 0x7fffffff
#define SSIZE_MAX INT_MAX
typedef int ssize_t;
#else
#include <limits.h>
#include <sys/types.h>
#endif
#ifndef BYTE_ORDER
#define LITTLE_ENDIAN 1234
#define BIG_ENDIAN 4321
#define BYTE_ORDER LITTLE_ENDIAN
#endif
#define PACK_STRUCT_STRUCT __attribute__((packed))
#define LWIP_PLATFORM_DIAG(x)
void vpn_assert(const char *what);                    /* tunnel.c */
#define LWIP_PLATFORM_ASSERT(x) vpn_assert(x)
uint32_t vpn_random(void);                            /* tunnel.c */
#define LWIP_RAND() vpn_random()
