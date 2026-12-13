#pragma once

// Single-threaded lwIP raw UDP API, serviced by cyw43_arch_poll().
#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_TCP 0
#define LWIP_DHCP 1
#define LWIP_UDP 1
#define LWIP_MULTICAST_TX_OPTIONS 1
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1
#define MEM_ALIGNMENT 4
#define MEM_SIZE 8000
#define PBUF_POOL_SIZE 12
#define LWIP_STATS 0
