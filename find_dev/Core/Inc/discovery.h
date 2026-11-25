/**
  ******************************************************************************
  * @file    discovery.h
  * @brief   UDP 设备发现与配置接口（socket0，端口 50000）
  *
  *          收到 DISCOVER 广播后回 REPLY，携带 MAC / IP / 掩码 / 网关 / IP 模式；
  *          收到 SET/SET_NAME/SET_ALL 可配置参数并写入内部 Flash 持久化。
  *          协议与上位机 host/device_finder.py 一致（大端，v1 累加和 / v2 CRC16）。
  *          socket 编号由 net_socket.h 统一分配，移植时只改该文件。
  ******************************************************************************
  */
#ifndef __DISCOVERY_H
#define __DISCOVERY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 复位内部状态（从 devcfg 载入 MAC/名称；socket 在轮询中按需打开） */
void discovery_init(void);

/** @brief 在主循环中周期调用，处理发现请求并按注册表分派应答 */
void discovery_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* __DISCOVERY_H */
