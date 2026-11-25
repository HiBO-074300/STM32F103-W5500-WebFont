/**
  ******************************************************************************
  * @file    discovery.c
  * @brief   UDP 设备发现与配置协议（socket0 / 50000）
  *
  *          协议与 host/device_finder.py 一致（大端）：
  *            帧头   26B: 'DVID' ver type session[4] target[6] src[6] seq[2] plen[2]
  *            校验    2B: 帧头+payload（大端）
  *                        v1 = 16 位累加和；v2 = CRC16-CCITT(0x1021, 初值 0xFFFF)
  *            REPLY payload 51B: name[32] ip[4] port[2] mode[1] fw[2] status[1]
  *                                + sn[4] gw[4] dhcp[1]（后 9B 为扩展，旧上位机只读前 42B）
  *            SET   payload  4B : ip[4]（旧格式，仅改 IP）
  *                            13B: dhcp[1] ip[4] sn[4] gw[4]（target 必须匹配本机 MAC）
  *            SET_NAME payload 1..32B: GBK 字节串（上位机按 GBK 编码，限长 32B）
  *            SET_ALL payload 14..45B: dhcp[1] ip[4] sn[4] gw[4] name[1..32]
  *                            一次写入全部配置，只回一个 ACK（上位机「保存配置」）
  *            ACK   payload  1B : result[1]（0=已接受）
  *            SET/SET_NAME/SET_ALL 应用成功后写内部 Flash 最后一页（0x0800FC00）持久化；
  *            上电由 devcfg_init() 读取，校验失败则用默认配置（MAC 由 UID 派生保证唯一）。
  *            v2 起 REPLY/ACK 也走广播回包（255.255.255.255:源端口），便于跨网段救砖；
  *            应答版本跟随请求版本，v1 旧上位机仍可互通。
  *
  *          分层结构（便于扩展，新增消息无需改动 discovery_parse / discovery_poll）：
  *            [校验层]   discovery_checksum / crc16 / calc
  *            [参数层]   discovery_params_t + parse_net / parse_all / apply
  *            [帧层]     discovery_frame_init / finalize / send（REPLY/ACK 共用）
  *            [处理层]   discovery_on_* 处理函数
  *            [注册表]   s_msg_table：消息类型 → 长度范围 / 目标规则 / 处理函数
  *            [诊断层]   LED 三态，可用 DISCOVERY_LED_ENABLE=0 整体关闭以便移植
  *            [入口]     discovery_init / discovery_poll
  *
  *          扩展新消息步骤：
  *            1. 定义 MSG_xxx 与载荷长度宏；
  *            2. 编写 discovery_on_xxx(const discovery_request_t *req, uint16_t port)；
  *            3. 在 s_msg_table 增加一行（类型/长度范围/目标规则/处理函数）；
  *            4. 如需新参数，扩展 discovery_params_t 与 discovery_params_parse_*。
  ******************************************************************************
  */
#include "discovery.h"
#include "devcfg.h"
#include "net_socket.h"
#include "w5500_port.h"
#include "netcfg.h"
#include "main.h"
#include "socket.h"

#include <string.h>

/*============================= 协议常量 ======================================*/
#define DISCOVERY_SOCKET     NET_SOCK_DISCOVERY
#define DISCOVERY_PORT       50000u
#define DISCOVERY_BUF_SIZE   128u

#define MSG_DISCOVER         1u
#define MSG_REPLY            2u
#define MSG_SET              3u
#define MSG_ACK              4u
#define MSG_SET_NAME         5u
#define MSG_SET_ALL          6u

#define DISC_VERSION_V1      1u
#define DISC_VERSION_V2      2u
#define DISC_VERSION         DISC_VERSION_V2

#define DISC_HEAD_LEN        26u
#define DISC_CRC_LEN         2u
#define DISC_PAYLOAD_OFF     (DISC_HEAD_LEN + DISC_CRC_LEN)   /* payload 起始偏移 = 28 */
#define DISC_PAYLOAD_LEN     42u
#define DISC_PAYLOAD_EXT     9u                       /* sn[4] gw[4] dhcp[1] */
#define DISC_REPLY_PAYLOAD   (DISC_PAYLOAD_LEN + DISC_PAYLOAD_EXT)
#define DISC_REPLY_LEN       (DISC_PAYLOAD_OFF + DISC_REPLY_PAYLOAD)
#define DISC_SET_IP_LEN      4u
#define DISC_SET_NET_LEN     13u                      /* dhcp[1] ip[4] sn[4] gw[4] */
#define DISC_NAME_MAX        32u                      /* REPLY name[32]，GBK 字节上限 */
#define DISC_SET_ALL_MIN     (DISC_SET_NET_LEN + 1u)  /* dhcp/ip/sn/gw + name[1] */
#define DISC_SET_ALL_MAX     (DISC_SET_NET_LEN + DISC_NAME_MAX)
#define DISC_ACK_PAYLOAD     1u
#define DISC_ACK_LEN         (DISC_PAYLOAD_OFF + DISC_ACK_PAYLOAD)

#define DEV_MODE_HTTP        1u
#define DEV_STATUS_OK        0u
#define DEV_FW_VER           0x0106u
#define DEV_HTTP_PORT        80u

/* 目标 MAC 匹配规则 */
#define TARGET_ANY           0u   /* 广播或指定本机 MAC 均可（发现请求） */
#define TARGET_EXACT         1u   /* 必须精确匹配本机 MAC（配置类请求） */

/*============================= 全局状态 ======================================*/
static const uint8_t s_magic[4] = { 'D', 'V', 'I', 'D' };
static uint8_t s_dev_name[DISC_NAME_MAX] = "STM32F103-W5500-WebFont";
static uint8_t s_mac[6];   /* 上电由 discovery_init() 从 devcfg 载入 */
static const uint8_t s_bcast[4] = { 255u, 255u, 255u, 255u };

static uint8_t s_rx[DISCOVERY_BUF_SIZE];
static uint8_t s_tx[DISCOVERY_BUF_SIZE];

/** 解析后的请求：所有处理函数只读此结构，不直接依赖缓冲区偏移 */
typedef struct
{
    uint8_t        ver;     /* 请求协议版本，应答跟随同版本 */
    uint8_t        type;    /* 消息类型 */
    uint16_t       plen;    /* payload 长度 */
    const uint8_t *raw;     /* 指向 s_rx，payload 在 raw[DISC_PAYLOAD_OFF] */
} discovery_request_t;

/*======================= 诊断层：LED 三态（可裁剪） ==========================*
 * 状态由 discovery_poll() 每周期刷新，非阻塞：
 *   心跳(1s 翻转)：程序在跑，无发现请求
 *   快闪(100ms)：收到 UDP 包但校验失败（广播到了，协议不匹配）
 *   常亮(1s)：应答发送成功（链路全通）
 * 移植到无该 LED 的工程：将 DISCOVERY_LED_ENABLE 定义为 0，无需改动其它代码。
 */
#ifndef DISCOVERY_LED_ENABLE
#define DISCOVERY_LED_ENABLE  1u
#endif

#if (DISCOVERY_LED_ENABLE != 0u)
#ifndef DISCOVERY_LED_PORT
#define DISCOVERY_LED_PORT  LED_GPIO_Port
#endif
#ifndef DISCOVERY_LED_PIN
#define DISCOVERY_LED_PIN   LED_Pin
#endif

typedef enum
{
    LED_HEARTBEAT = 0u,
    LED_RX_FLASH,
    LED_REPLY_ON
} led_mode_t;

static led_mode_t s_led_mode = LED_HEARTBEAT;
static uint32_t s_led_until = 0u;
static uint32_t s_led_toggle = 0u;
static uint8_t s_led_state = 0u;

#define LED_HEARTBEAT_MS   1000u
#define LED_RX_FLASH_MS    100u
#define LED_RX_FLASH_HOLD  600u
#define LED_REPLY_HOLD     1000u
#endif /* DISCOVERY_LED_ENABLE */

static void discovery_led_write(uint8_t on)
{
#if (DISCOVERY_LED_ENABLE != 0u)
    HAL_GPIO_WritePin(DISCOVERY_LED_PORT, DISCOVERY_LED_PIN,
                      (on != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
    (void)on;
#endif
}

static void discovery_led_enter(uint32_t hold_ms, uint8_t flash)
{
#if (DISCOVERY_LED_ENABLE != 0u)
    s_led_mode = (flash != 0u) ? LED_RX_FLASH : LED_REPLY_ON;
    s_led_until = HAL_GetTick() + hold_ms;
    s_led_toggle = HAL_GetTick();
#else
    (void)hold_ms;
    (void)flash;
#endif
}

/** 收到任意 UDP 包：标记快闪（若随后应答成功会被常亮覆盖） */
static void discovery_led_rx(void)
{
#if (DISCOVERY_LED_ENABLE != 0u)
    if (s_led_mode != LED_REPLY_ON)
    {
        discovery_led_enter(LED_RX_FLASH_HOLD, 1u);
    }
#endif
}

/** 应答发送成功：标记常亮 */
static void discovery_led_reply(void)
{
#if (DISCOVERY_LED_ENABLE != 0u)
    discovery_led_enter(LED_REPLY_HOLD, 0u);
#endif
}

/** 主循环周期调用，刷新 LED 状态 */
static void discovery_led_poll(void)
{
#if (DISCOVERY_LED_ENABLE != 0u)
    uint32_t now = HAL_GetTick();
    uint32_t period;

    if ((s_led_mode != LED_HEARTBEAT) && ((now - s_led_until) < 0x7FFFFFFFu) &&
        (now >= s_led_until))
    {
        s_led_mode = LED_HEARTBEAT;
    }

    if (s_led_mode == LED_REPLY_ON)
    {
        discovery_led_write(1u);
        return;
    }

    period = (s_led_mode == LED_RX_FLASH) ? LED_RX_FLASH_MS : LED_HEARTBEAT_MS;
    if ((now - s_led_toggle) >= period)
    {
        s_led_toggle = now;
        s_led_state ^= 1u;
        discovery_led_write(s_led_state);
    }
#endif
}

/*============================= 校验层 ========================================*/
/** v1 累加和：帧头..plen + payload，与旧版上位机 _checksum 一致 */
static uint16_t discovery_checksum(const uint8_t *data, uint16_t len)
{
    uint32_t sum = 0u;
    uint16_t i;

    for (i = 0u; i < len; i++)
    {
        sum += data[i];
    }
    return (uint16_t)(sum & 0xFFFFu);
}

/** v2 CRC16-CCITT-FALSE：多项式 0x1021，初值由调用方给出（分段计算用） */
static uint16_t discovery_crc16(const uint8_t *data, uint16_t len, uint16_t crc)
{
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

/** 按版本计算整包校验：帧头(26B) 与 payload 分段，跳过中间 2B 校验字段 */
static uint16_t discovery_calc(uint8_t ver, const uint8_t *head,
                               uint16_t head_len, const uint8_t *payload,
                               uint16_t plen)
{
    if (ver == DISC_VERSION_V2)
    {
        uint16_t crc = discovery_crc16(head, head_len, 0xFFFFu);
        return discovery_crc16(payload, plen, crc);
    }
    return (uint16_t)(discovery_checksum(head, head_len) +
                      discovery_checksum(payload, plen));
}

static uint8_t discovery_is_broadcast(const uint8_t *mac)
{
    uint8_t i;

    for (i = 0u; i < 6u; i++)
    {
        if (mac[i] != 0xFFu)
        {
            return 0u;
        }
    }
    return 1u;
}

/*============================= 参数层 ========================================*/
/** 统一配置参数结构：SET / SET_ALL 解析后都填此结构，再一次性应用与落盘 */
typedef struct
{
    uint8_t  mode;                    /* NETCFG_MODE_STATIC / NETCFG_MODE_DHCP */
    uint8_t  ip[4];
    uint8_t  sn[4];
    uint8_t  gw[4];
    uint8_t  name[DISC_NAME_MAX];
    uint16_t name_len;                /* 0 表示不改名称 */
    uint8_t  has_net;                 /* 1 表示含网络参数 */
} discovery_params_t;

/** 解析网络参数；len==4 为旧格式（仅 IP，沿用当前掩码/网关/模式） */
static void discovery_params_parse_net(const uint8_t *buf, uint16_t len,
                                       discovery_params_t *out)
{
    const netcfg_t *cur = netcfg_get();

    memset(out, 0, sizeof(*out));
    out->has_net = 1u;
    if (len == DISC_SET_NET_LEN)
    {
        out->mode = (buf[0] != 0u) ? NETCFG_MODE_DHCP : NETCFG_MODE_STATIC;
        memcpy(out->ip, &buf[1], 4);
        memcpy(out->sn, &buf[5], 4);
        memcpy(out->gw, &buf[9], 4);
    }
    else
    {
        out->mode = cur->mode;
        memcpy(out->ip, buf, 4);
        memcpy(out->sn, cur->sn, 4);
        memcpy(out->gw, cur->gw, 4);
    }
}

/** 解析 SET_ALL：前 13B 网络参数 + 余下 GBK 名称 */
static uint8_t discovery_params_parse_all(const uint8_t *buf, uint16_t len,
                                          discovery_params_t *out)
{
    uint16_t name_len = (uint16_t)(len - DISC_SET_NET_LEN);

    if ((buf == NULL) || (out == NULL) ||
        (name_len == 0u) || (name_len > DISC_NAME_MAX))
    {
        return 0u;
    }
    discovery_params_parse_net(buf, DISC_SET_NET_LEN, out);
    memcpy(out->name, &buf[DISC_SET_NET_LEN], name_len);
    out->name_len = name_len;
    return 1u;
}

/** 统一应用参数并持久化：0 成功 */
static uint8_t discovery_params_apply(const discovery_params_t *p)
{
    if ((p == NULL) || ((p->has_net == 0u) && (p->name_len == 0u)))
    {
        return 1u;
    }
    if (p->has_net != 0u)
    {
        (void)netcfg_apply(p->mode, p->ip, p->sn, p->gw);
    }
    if (p->name_len != 0u)
    {
        memset(s_dev_name, 0, sizeof(s_dev_name));
        memcpy(s_dev_name, p->name, p->name_len);
        devcfg_set_name(p->name, p->name_len);
    }
    return devcfg_save();
}

/*============================= 帧层 ==========================================*/
/** 统一填写 26B 帧头；session/seq 原样带回，target=请求方 src，src=本机 MAC */
static void discovery_frame_init(const discovery_request_t *req,
                                 uint8_t type, uint16_t plen)
{
    const uint8_t *raw = req->raw;

    memcpy(&s_tx[0], s_magic, 4);
    s_tx[4] = req->ver;
    s_tx[5] = type;
    memcpy(&s_tx[6], &raw[6], 4);       /* session */
    memcpy(&s_tx[10], &raw[16], 6);     /* target = 请求方标识 */
    memcpy(&s_tx[16], s_mac, 6);        /* src = 本机 MAC */
    memcpy(&s_tx[22], &raw[22], 2);     /* seq */
    s_tx[24] = (uint8_t)(plen >> 8);
    s_tx[25] = (uint8_t)(plen & 0xFFu);
}

/** 按请求版本计算并写入 2B 校验；调用前 payload 必须已填入 s_tx[28..] */
static void discovery_frame_finalize(const discovery_request_t *req,
                                     uint16_t plen)
{
    uint16_t cs = discovery_calc(req->ver, s_tx, DISC_HEAD_LEN,
                                 &s_tx[DISC_PAYLOAD_OFF], plen);

    s_tx[26] = (uint8_t)(cs >> 8);
    s_tx[27] = (uint8_t)(cs & 0xFFu);
}

/** 统一广播发送应答；成功返回 1，并触发 LED 常亮 */
static uint8_t discovery_frame_send(uint16_t frame_len, uint16_t peer_port)
{
    if (sendto(DISCOVERY_SOCKET, s_tx, frame_len,
               (uint8_t *)s_bcast, peer_port) > 0)
    {
        discovery_led_reply();
        return 1u;
    }
    return 0u;
}

/** 构造并广播 ACK；返回 1 表示已送达（参数应用由调用方在其后执行） */
static uint8_t discovery_send_ack(const discovery_request_t *req, uint16_t peer_port)
{
    discovery_frame_init(req, MSG_ACK, DISC_ACK_PAYLOAD);
    s_tx[DISC_PAYLOAD_OFF] = 0u;        /* result=0：命令已接受 */
    discovery_frame_finalize(req, DISC_ACK_PAYLOAD);
    return discovery_frame_send(DISC_ACK_LEN, peer_port);
}

/*============================= 处理层 ========================================*/
/** DISCOVER：回报设备信息，前 42B 保持旧上位机兼容 */
static void discovery_on_discover(const discovery_request_t *req, uint16_t peer_port)
{
    const netcfg_t *cfg = netcfg_get();
    uint8_t *payload = &s_tx[DISC_PAYLOAD_OFF];
    uint16_t off = 0u;

    discovery_frame_init(req, MSG_REPLY, DISC_REPLY_PAYLOAD);

    memcpy(&payload[off], s_dev_name, 32);
    off += 32u;
    memcpy(&payload[off], cfg->ip, 4);
    off += 4u;
    payload[off++] = (uint8_t)(DEV_HTTP_PORT >> 8);
    payload[off++] = (uint8_t)(DEV_HTTP_PORT & 0xFFu);
    payload[off++] = DEV_MODE_HTTP;
    payload[off++] = (uint8_t)(DEV_FW_VER >> 8);
    payload[off++] = (uint8_t)(DEV_FW_VER & 0xFFu);
    payload[off++] = (cfg->status == NETCFG_ST_READY) ? DEV_STATUS_OK : cfg->status;

    /* 扩展 9B：子网掩码 / 网关 / IP 模式（0 静态 1 DHCP） */
    memcpy(&payload[off], cfg->sn, 4);
    off += 4u;
    memcpy(&payload[off], cfg->gw, 4);
    off += 4u;
    payload[off] = (cfg->mode == NETCFG_MODE_DHCP) ? 1u : 0u;

    discovery_frame_finalize(req, DISC_REPLY_PAYLOAD);
    (void)discovery_frame_send(DISC_REPLY_LEN, peer_port);
}

/** SET：先回 ACK 再应用（DHCP 切换会把 SIPR 置 0，先应答保证送达） */
static void discovery_on_set(const discovery_request_t *req, uint16_t peer_port)
{
    discovery_params_t params;

    if (discovery_send_ack(req, peer_port) != 0u)
    {
        discovery_params_parse_net(&req->raw[DISC_PAYLOAD_OFF], req->plen, &params);
        (void)discovery_params_apply(&params);
    }
}

/** SET_NAME：先回 ACK 再应用名称 */
static void discovery_on_set_name(const discovery_request_t *req, uint16_t peer_port)
{
    discovery_params_t params;

    if (discovery_send_ack(req, peer_port) != 0u)
    {
        memset(&params, 0, sizeof(params));
        params.name_len = req->plen;
        memcpy(params.name, &req->raw[DISC_PAYLOAD_OFF], req->plen);
        (void)discovery_params_apply(&params);
    }
}

/** SET_ALL：先回 ACK 再应用全部参数 */
static void discovery_on_set_all(const discovery_request_t *req, uint16_t peer_port)
{
    discovery_params_t params;

    if (discovery_send_ack(req, peer_port) != 0u)
    {
        if (discovery_params_parse_all(&req->raw[DISC_PAYLOAD_OFF],
                                       req->plen, &params) != 0u)
        {
            (void)discovery_params_apply(&params);
        }
    }
}

/*============================= 注册表（扩展点） ==============================*/
typedef void (*discovery_handler_t)(const discovery_request_t *req,
                                    uint16_t peer_port);

typedef struct
{
    uint8_t             type;        /* 消息类型 */
    uint16_t            min_plen;    /* payload 长度下限 */
    uint16_t            max_plen;    /* payload 长度上限 */
    uint8_t             target;      /* TARGET_ANY / TARGET_EXACT */
    discovery_handler_t handler;     /* 处理函数 */
} discovery_msg_t;

/** 协议消息注册表：新增消息只需增加一行，parse/poll 无需改动 */
static const discovery_msg_t s_msg_table[] =
{
    { MSG_DISCOVER, 0u,                 0u,            TARGET_ANY,    discovery_on_discover },
    { MSG_SET,      DISC_SET_IP_LEN,    DISC_SET_NET_LEN, TARGET_EXACT, discovery_on_set },
    { MSG_SET_NAME, 1u,                 DISC_NAME_MAX, TARGET_EXACT, discovery_on_set_name },
    { MSG_SET_ALL,  DISC_SET_ALL_MIN,   DISC_SET_ALL_MAX, TARGET_EXACT, discovery_on_set_all }
};

#define DISC_MSG_COUNT  (sizeof(s_msg_table) / sizeof(s_msg_table[0]))

static const discovery_msg_t *discovery_find_msg(uint8_t type)
{
    uint16_t i;

    for (i = 0u; i < DISC_MSG_COUNT; i++)
    {
        if (s_msg_table[i].type == type)
        {
            return &s_msg_table[i];
        }
    }
    return NULL;
}

/*============================= 解析入口 ======================================*/
/**
 * 校验帧头（magic/版本/长度/target/校验）并填充请求结构。
 * @return 1 合法；0 无效。合法时 req 已填好，可直接交给注册表里的处理函数。
 */
static uint8_t discovery_parse(const uint8_t *buf, uint16_t len,
                               discovery_request_t *req)
{
    const discovery_msg_t *msg;
    uint16_t plen;
    uint16_t cs_recv;
    uint16_t cs_calc;
    uint8_t ver;

    if ((buf == NULL) || (req == NULL) || (len < (DISC_HEAD_LEN + DISC_CRC_LEN)))
    {
        return 0u;
    }
    if (memcmp(buf, s_magic, 4) != 0)
    {
        return 0u;
    }

    ver = buf[4];
    if ((ver != DISC_VERSION_V1) && (ver != DISC_VERSION_V2))
    {
        return 0u;
    }

    msg = discovery_find_msg(buf[5]);
    if (msg == NULL)
    {
        return 0u;
    }

    plen = ((uint16_t)buf[24] << 8) | buf[25];
    if ((len != (DISC_PAYLOAD_OFF + plen)) ||
        (plen < msg->min_plen) || (plen > msg->max_plen))
    {
        return 0u;
    }

    cs_recv = ((uint16_t)buf[26] << 8) | buf[27];
    cs_calc = discovery_calc(ver, buf, DISC_HEAD_LEN,
                             buf + DISC_PAYLOAD_OFF, plen);
    if (cs_recv != cs_calc)
    {
        return 0u;
    }

    if (msg->target == TARGET_EXACT)
    {
        if (memcmp(&buf[10], s_mac, 6) != 0)
        {
            return 0u;
        }
    }
    else if ((discovery_is_broadcast(&buf[10]) == 0u) &&
             (memcmp(&buf[10], s_mac, 6) != 0))
    {
        return 0u;
    }

    req->ver = ver;
    req->type = buf[5];
    req->plen = plen;
    req->raw = buf;
    return 1u;
}

/*============================= 对外入口 ======================================*/
void discovery_init(void)
{
    const devcfg_t *cfg = devcfg_get();

    /* MAC 来自 devcfg（Flash 已保存值或 UID 派生值），保证多设备唯一 */
    memcpy(s_mac, cfg->mac, 6);
    memcpy(s_dev_name, cfg->name, DISC_NAME_MAX);
    /* socket 在 poll 中按需打开，无需额外状态 */
}

void discovery_poll(void)
{
    const discovery_msg_t *msg;
    discovery_request_t req;
    uint16_t ready;
    int32_t len;
    uint8_t peer_ip[4];
    uint16_t peer_port;

    discovery_led_poll();

    if (getSn_SR(DISCOVERY_SOCKET) == SOCK_CLOSED)
    {
        (void)socket(DISCOVERY_SOCKET, Sn_MR_UDP, DISCOVERY_PORT, 0u);
        return;
    }
    if (getSn_SR(DISCOVERY_SOCKET) != SOCK_UDP)
    {
        return;
    }

    ready = getSn_RX_RSR(DISCOVERY_SOCKET);
    if (ready == 0u)
    {
        return;
    }
    if (ready > DISCOVERY_BUF_SIZE)
    {
        ready = DISCOVERY_BUF_SIZE;
    }

    len = recvfrom(DISCOVERY_SOCKET, s_rx, ready, peer_ip, &peer_port);
    (void)peer_ip;   /* ioLibrary 要求传入地址缓冲；v2 统一广播回包，源 IP 不再使用 */
    if (len <= 0)
    {
        return;
    }

    /* v2 双方均广播：忽略其它设备/上位机的 REPLY/ACK，避免 LED 误指示 */
    if ((len >= 6) && (memcmp(s_rx, s_magic, 4) == 0) &&
        ((s_rx[5] == MSG_REPLY) || (s_rx[5] == MSG_ACK)))
    {
        return;
    }

    discovery_led_rx();
    if (discovery_parse(s_rx, (uint16_t)len, &req) == 0u)
    {
        return;
    }

    msg = discovery_find_msg(req.type);
    if ((msg != NULL) && (msg->handler != NULL))
    {
        msg->handler(&req, peer_port);
    }
}
