/**
  ******************************************************************************
  * @file    devcfg.h
  * @brief   设备配置持久化：STM32F103C8 内部 Flash 最后一页（1KB）
  *          - 上电读取，magic + CRC 校验通过则使用已保存配置
  *          - 未写入 / 校验失败则用默认配置（MAC 由芯片 UID 派生，保证多设备唯一）
  ******************************************************************************
  */
#ifndef __DEVCFG_H
#define __DEVCFG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DEVCFG_MODE_STATIC   0u
#define DEVCFG_MODE_DHCP     1u

typedef struct
{
    uint32_t magic;
    uint8_t  version;
    uint8_t  mode;
    uint8_t  ip[4];
    uint8_t  sn[4];
    uint8_t  gw[4];
    uint8_t  dns[4];
    uint8_t  mac[6];
    uint8_t  name[32];
    uint16_t crc;
} devcfg_t;

/** @brief 上电加载配置；应在 w5500_port_init() 之前调用 */
void devcfg_init(void);

/** @brief 读取当前配置（只读） */
const devcfg_t *devcfg_get(void);

/** @brief 把当前 g_cfg 写入 Flash 最后一页；@retval 0 成功 */
uint8_t devcfg_save(void);

/** @brief 更新网络参数（不写 Flash，供 netcfg 调用） */
void devcfg_set_net(uint8_t mode, const uint8_t *ip,
                    const uint8_t *sn, const uint8_t *gw);

/** @brief 更新设备名称（不写 Flash，供 discovery 调用） */
void devcfg_set_name(const uint8_t *name, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __DEVCFG_H */
