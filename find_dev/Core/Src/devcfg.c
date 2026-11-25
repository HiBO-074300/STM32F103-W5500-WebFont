/**
  ******************************************************************************
  * @file    devcfg.c
  * @brief   设备配置持久化（STM32F103C8 内部 Flash 最后一页 0x0800FC00）
  *          STM32F1 内部 Flash 按页擦除，C8 为 64KB / 1KB 每页，共 64 页。
  *          配置结构远小于 1KB，占用最后一页不会影响前面的程序区。
  ******************************************************************************
  */
#include "devcfg.h"
#include "w5500_port.h"
#include "main.h"
#include "stm32f1xx_hal_flash_ex.h"

#include <string.h>
#include <stddef.h>

#define DEVCFG_FLASH_ADDR   0x0800FC00u   /* 64KB - 1KB，最后一页起始 */
#define DEVCFG_MAGIC        0x44435646u   /* "DVCF" */
#define DEVCFG_VERSION      1u
#define DEVCFG_CRC_LEN      offsetof(devcfg_t, crc)   /* 仅覆盖 crc 之前的字段（60B） */

static devcfg_t g_cfg;

/** CRC16-CCITT-FALSE，与协议 v2 校验算法一致 */
static uint16_t devcfg_crc16(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFFu;
    uint16_t i;
    uint8_t bit;

    for (i = 0u; i < len; i++)
    {
        crc ^= ((uint16_t)data[i] << 8);
        for (bit = 0u; bit < 8u; bit++)
        {
            if ((crc & 0x8000u) != 0u)
            {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

/** 默认配置：网络参数取编译期常量，MAC 由芯片 UID 派生 */
static void devcfg_default(devcfg_t *cfg)
{
    const uint8_t ip[4]  = { NET_IP_ADDR };
    const uint8_t sn[4]  = { NET_MASK_ADDR };
    const uint8_t gw[4]  = { NET_GW_ADDR };
    const uint8_t dns[4] = { NET_DNS_ADDR };
    const uint32_t *uid = (const uint32_t *)0x1FFFF7E8u;

    memset(cfg, 0, sizeof(*cfg));
    cfg->magic = DEVCFG_MAGIC;
    cfg->version = DEVCFG_VERSION;
    cfg->mode = DEVCFG_MODE_STATIC;
    memcpy(cfg->ip, ip, 4);
    memcpy(cfg->sn, sn, 4);
    memcpy(cfg->gw, gw, 4);
    memcpy(cfg->dns, dns, 4);
    memcpy(cfg->name, "STM32F103-W5500-WebFont", 23);

    /* 02:08:DC 为本地管理单播 OUI，后 3 字节取 UID 低 24 位，保证每片唯一 */
    cfg->mac[0] = 0x02u;
    cfg->mac[1] = 0x08u;
    cfg->mac[2] = 0xDCu;
    cfg->mac[3] = (uint8_t)(uid[2]);
    cfg->mac[4] = (uint8_t)(uid[2] >> 8);
    cfg->mac[5] = (uint8_t)(uid[2] >> 16);
}

void devcfg_init(void)
{
    const devcfg_t *flash = (const devcfg_t *)DEVCFG_FLASH_ADDR;

    if ((flash->magic == DEVCFG_MAGIC) && (flash->version == DEVCFG_VERSION))
    {
        if (devcfg_crc16((const uint8_t *)flash, (uint16_t)DEVCFG_CRC_LEN) ==
            flash->crc)
        {
            memcpy(&g_cfg, flash, sizeof(g_cfg));
            return;
        }
    }
    devcfg_default(&g_cfg);
}

const devcfg_t *devcfg_get(void)
{
    return &g_cfg;
}

uint8_t devcfg_save(void)
{
    FLASH_EraseInitTypeDef erase;
    uint32_t page_error = 0u;
    uint32_t primask;
    uint32_t addr = DEVCFG_FLASH_ADDR;
    uint16_t i;
    uint8_t ret = 0u;

    g_cfg.magic = DEVCFG_MAGIC;
    g_cfg.version = DEVCFG_VERSION;
    g_cfg.crc = devcfg_crc16((const uint8_t *)&g_cfg, (uint16_t)DEVCFG_CRC_LEN);

    primask = __get_PRIMASK();
    __disable_irq();
    HAL_FLASH_Unlock();

    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = DEVCFG_FLASH_ADDR;
    erase.NbPages = 1u;
    if (HAL_FLASHEx_Erase(&erase, &page_error) == HAL_OK)
    {
        for (i = 0u; i < (uint16_t)(sizeof(devcfg_t) / 2u); i++)
        {
            uint16_t word = ((const uint16_t *)&g_cfg)[i];
            if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,
                                  addr, (uint64_t)word) != HAL_OK)
            {
                ret = 1u;
                break;
            }
            addr += 2u;
        }
    }
    else
    {
        ret = 1u;
    }

    HAL_FLASH_Lock();
    if (primask == 0u)
    {
        __enable_irq();
    }
    return ret;
}

void devcfg_set_net(uint8_t mode, const uint8_t *ip,
                    const uint8_t *sn, const uint8_t *gw)
{
    if ((ip == NULL) || (sn == NULL) || (gw == NULL))
    {
        return;
    }
    g_cfg.mode = mode;
    memcpy(g_cfg.ip, ip, 4);
    memcpy(g_cfg.sn, sn, 4);
    memcpy(g_cfg.gw, gw, 4);
}

void devcfg_set_name(const uint8_t *name, uint16_t len)
{
    if ((name == NULL) || (len == 0u) || (len > sizeof(g_cfg.name)))
    {
        return;
    }
    memset(g_cfg.name, 0, sizeof(g_cfg.name));
    memcpy(g_cfg.name, name, len);
}
