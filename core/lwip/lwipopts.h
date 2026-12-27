/* lwipopts.h - lwIP as this app uses it: IPv4, outgoing TCP and DNS, all on one thread */
#pragma once
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_NETCONN 0
#define LWIP_SOCKET 0
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define LWIP_ARP 0
#define LWIP_ETHERNET 0
#define LWIP_ICMP 1                                   /* so that a ping from home answers "is the car there?" */
#define LWIP_RAW 0
#define LWIP_DHCP 0
#define LWIP_AUTOIP 0
#define LWIP_IGMP 0
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define IP_FORWARD 0
#define LWIP_NETIF_LOOPBACK 0
#define LWIP_HAVE_LOOPIF 0
#define LWIP_STATS 0
#define LWIP_TCP 1
#define LWIP_UDP 1
#define LWIP_DNS 1
#define DNS_TABLE_SIZE 8
#define DNS_MAX_NAME_LENGTH 200
#define MEM_ALIGNMENT 8
#define MEM_SIZE (512 * 1024)
#define MEMP_NUM_PBUF 64
#define MEMP_NUM_UDP_PCB 8
#define MEMP_NUM_TCP_PCB 40                           /* closed ones stay for a while */
#define MEMP_NUM_TCP_PCB_LISTEN 1
#define MEMP_NUM_TCP_SEG 512
#define PBUF_POOL_SIZE 4                              /* what comes in is taken from the heap */
#define TCP_MSS 1240                                  /* for 1280 bytes in the tunnel: fits every network */
#define TCP_WND (32 * TCP_MSS)
#define TCP_SND_BUF (16 * TCP_MSS)
#define TCP_SND_QUEUELEN 64
#define TCP_QUEUE_OOSEQ 1
#define LWIP_DISABLE_TCP_SANITY_CHECKS 1               /* it reckons with the pool, which is not used here */
#define TCP_MSL 5000UL
#define LWIP_TCP_KEEPALIVE 1
#define CHECKSUM_CHECK_TCP 1
