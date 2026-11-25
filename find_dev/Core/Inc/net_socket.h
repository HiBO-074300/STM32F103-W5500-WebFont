/**
  ******************************************************************************
  * @file    net_socket.h
  * @brief   W5500 socket 资源统一分配表
  *
  *          所有网络模块必须通过本文件的宏引用 socket 编号，禁止在模块内
  *          硬编码数字。移植到不同芯片/不同 socket 规划时只需修改本文件。
  *
  *            SOCKET 0 : UDP 50000  设备发现 / 配置（discovery.c）
  *            SOCKET 1 : TCP 80     HTTP 网页服务（http_server.c）
  *            SOCKET 2 : UDP 68     DHCP 客户端（netcfg.c）
  *            SOCKET 3~7: 预留
  *
  *          W5500 每个 socket 的 TX/RX 缓冲大小在 w5500_port.c 中统一配置。
  ******************************************************************************
  */
#ifndef __NET_SOCKET_H
#define __NET_SOCKET_H

#include <stdint.h>

#define NET_SOCK_DISCOVERY   0u   /* UDP 设备发现与配置 */
#define NET_SOCK_HTTP        1u   /* TCP HTTP 服务 */
#define NET_SOCK_DHCP        2u   /* UDP DHCP 客户端 */

#endif /* __NET_SOCKET_H */
