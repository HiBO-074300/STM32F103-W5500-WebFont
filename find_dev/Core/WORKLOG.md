# 工作日志

> 本文件按 `Core/AGENTS.md` 规则记录对代码库的每一次实质性操作。编号连续，永不重复、永不跳号、永不回改历史条目。若历史记录有误，新增「记录修正」条目说明，而非覆盖原条目。

### [1] 复制 WIZnet ioLibrary W5500 驱动到工程
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：依赖变更
- 触发来源：用户需求原文摘要「使用 D:\Desktop\NET_TEST\net_tsat 做参考，使用当前工程 SPI1 做网口，在 192.168.97.138 建立网页」
- 问题现象 / 需求描述：当前工程无任何以太网控制器驱动，无法实现网口功能。
- 根本原因：原工程仅含 HAL 外设初始化，缺少 W5500 驱动与 TCP/IP 协议栈源码。
- 改动位置：`Core/ioLibrary/Ethernet/wizchip_conf.c/.h`、`Core/ioLibrary/Ethernet/socket.c/.h`、`Core/ioLibrary/Ethernet/W5500/w5500.c/.h`
- 改动内容：从参考工程复制上述 6 个文件到当前工程（原无 → 新增）。
- 影响范围：网络模块依赖；需配合记录 6 增加 Keil 头文件路径与源文件分组。
- 验证方式：PowerShell `Get-ChildItem` 确认 6 个文件及大小；`gcc -fsyntax-only` 语法检查通过。
- 遗留风险 / 待办：未在 Keil/硬件上实际编译运行。
- 关联记录：2、6

### [2] 新增 W5500 移植层（SPI1 / CS_NET / RST / INT）
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：同上
- 问题现象 / 需求描述：需把 ioLibrary 的平台相关回调对接到本工程的 SPI1、CS_NET(PA4)、RST(PA1)、INT(PA0)，并写入静态 IP 192.168.97.138。
- 根本原因：ioLibrary 要求平台提供 CS/SPI/临界区回调及硬件复位；参考工程引脚定义（RST=PA3、INT=PA2）与本工程不同。
- 改动位置：`Core/Inc/w5500_port.h`、`Core/Src/w5500_port.c`
- 改动内容：新增文件。关键实现：
  - `w5500_cs_select/deselect` → `CS_NET_GPIO_Port / CS_NET_Pin`
  - `w5500_spi_readbyte/writebyte/readburst/writeburst` → 阻塞式 `HAL_SPI_*` API
  - `w5500_hw_reset()` → RST 低 10ms / 高 200ms
  - `w5500_port_init()` → 注册回调、`wizchip_init()`、校验 `getVERSIONR()==0x04`、`wizchip_setnetinfo()` 写入 MAC/IP/MASK/GW/DNS、`setSIMR(0xFF)`
  - `HAL_GPIO_EXTI_Callback()` → 置位 `s_int_event`
- 影响范围：`main.c` 调用 `w5500_port_init` / `w5500_int_event_take`；`gpio.c` / `stm32f1xx_it.c` 提供 INT 引脚与中断；`http_server.c` 调用 `w5500_get_link`。
- 验证方式：`gcc -fsyntax-only` 通过；未上板验证。
- 遗留风险 / 待办：未验证 W5500 实际 SPI 通信与 PHY 链路；初始化失败会进入 `Error_Handler()` 死循环。
- 关联记录：1、4、5

### [3] 新增简易 HTTP 测试页服务
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：同上
- 问题现象 / 需求描述：需在 `192.168.97.138:80` 提供网页测试页。
- 根本原因：工程无 HTTP 服务实现。
- 改动位置：`Core/Inc/http_server.h`、`Core/Src/http_server.c`
- 改动内容：新增文件。`HTTP_PAGE` 为静态 HTML（内联 CSS/JS，显示 IP/请求数/运行时间/链路状态，每秒 `fetch('/api/status')`）；`http_server_poll()` 状态机处理 `SOCK_CLOSED/INIT/ESTABLISHED/CLOSE_WAIT`；`http_send()` 分块发送；`http_respond()` 构造响应头；路由 `/`、`/index.html`、`/api/status`、404。另：阻塞式 socket（`socket(...,0)`）、等待 `Sn_IR_SENDOK`、CSS 中 `42%%` 修正为 `42%`。
- 影响范围：`main.c` 调用 `http_server_init` / `http_server_poll`；依赖 `w5500_port.h`、`socket.h`、`w5500.h`。
- 验证方式：`gcc -fsyntax-only` 通过；HTML 字符串人工检查；未上板验证。
- 遗留风险 / 待办：单次 `recv()` 处理一个请求，超长/分片请求可能解析不全；不支持并发连接。
- 关联记录：2、4

### [4] main.c 接入网络初始化与主循环
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：同上
- 问题现象 / 需求描述：原 `main.c` 仅初始化外设后进入空循环，未启动网络。
- 根本原因：缺少网络模块调用入口。
- 改动位置：`Core/Src/main.c`（`USER CODE BEGIN Includes` 行 29-32；`USER CODE BEGIN 2` 行 99-105；`USER CODE BEGIN 3` 行 113-118）
- 改动内容：
  - 修改前：无相关 include 与调用，while 循环为空。
  - 修改后：增加 `#include "w5500_port.h"` / `#include "http_server.h"`；调用 `w5500_port_init()`（失败进 `Error_Handler()`）和 `http_server_init()`；while 中调用 `http_server_poll()`，`w5500_int_event_take()` 非零时翻转 `LED_Pin`。
- 影响范围：程序启动流程；LED(PA8) 指示。
- 验证方式：`gcc -fsyntax-only` 通过；未上板。
- 遗留风险 / 待办：`Error_Handler()` 为死循环，无超时恢复。
- 关联记录：2、3、5

### [5] INT 引脚改为 EXTI0 下降沿并使能中断
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户原文「有其他的引脚，中断INT、RST、CS_NET」
- 问题现象 / 需求描述：原工程 INT(PA0) 为上升沿、无上拉，且无 `EXTI0_IRQHandler`，一旦触发会落入 `Default_Handler` 死循环；W5500 INTn 为低有效。
- 根本原因：引脚模式与 W5500 INTn 有效电平不匹配，且缺少中断服务程序。
- 改动位置：`Core/Src/gpio.c`（INT 配置段）；`Core/Src/stm32f1xx_it.c`（`USER CODE BEGIN 1`）
- 改动内容：
  - 修改前：`GPIO_MODE_IT_RISING` + `GPIO_NOPULL`，无 NVIC 显式配置，无 ISR。
  - 修改后：`GPIO_MODE_IT_FALLING` + `GPIO_PULLUP`，`HAL_NVIC_SetPriority(EXTI0_IRQn,1,0)` + `HAL_NVIC_EnableIRQ(EXTI0_IRQn)`；新增 `EXTI0_IRQHandler()` 调用 `HAL_GPIO_EXTI_IRQHandler(INT_Pin)`。
- 影响范围：PA0 中断；`w5500_port.c` 中的 `HAL_GPIO_EXTI_Callback`。
- 验证方式：`gcc -fsyntax-only` 通过；未上板。
- 遗留风险 / 待办：未验证 W5500 实际是否输出 INTn 低脉冲。
- 关联记录：2、4

### [6] Keil 工程增加网络模块配置
- 时间：2026-11-19（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：新增源文件后需让 Keil 识别。
- 问题现象 / 需求描述：新增的 `.c/.h` 未加入 Keil 工程，无法编译。
- 根本原因：`NET_test.uvprojx` 未包含新文件路径与 include 路径。
- 改动位置：`MDK-ARM/NET_test.uvprojx`（`Cads/VariousControls/IncludePath`、`Groups` 末尾）
- 改动内容：
  - `IncludePath` 增加 `../Core/ioLibrary/Ethernet` 与 `../Core/ioLibrary/Ethernet/W5500`。
  - `Groups` 新增 `Network/W5500` 分组，含 `w5500_port.c`、`http_server.c`、`wizchip_conf.c`、`socket.c`、`w5500.c`。
- 影响范围：编译构建。
- 验证方式：PowerShell `[xml]` 解析通过（输出 `XML OK`）；未在 Keil 中实际编译。
- 遗留风险 / 待办：ARMCC 特有警告/错误未验证。
- 关联记录：1、2、3

### [7] 复制字库源码并适配 F2_CS 与硬件 SPI 兼容开关
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：依赖变更
- 触发来源：用户需求「这是一个flash的字库，源文件使用的是硬件的SPI可是现在使用的SPI使用的是软件的引脚，希望兼容原来的硬件的代码……字库使用的是F2_CS的引脚」
- 问题现象 / 需求描述：当前工程无字库读取代码；参考工程字库 CS 为 PD5，且 SPI 收发函数直接绑定硬件 `hspi1`，与本工程 F2_CS(PA15) 及软件 SPI 不匹配。
- 根本原因：`Fontlib.h` 中 `FONT_CS_0/1` 指向 `CS_GPIO_Port/CS_Pin(PD5)`；`Fontlib.c` 内直接定义 `SPI_ReadByte/SPI_WriteByte` 调用 `HAL_SPI_Receive(&hspi1,...)`。
- 改动位置：`Core/Src/Fontlib.c` 第 13–30 行；`Core/Inc/Fontlib.h` 第 16–29 行；新增 `Core/Inc/word_stock.h`（36 KB 字模常量表）
- 改动内容：
  - 修改前：`#define FONT_CS_0 HAL_GPIO_WritePin(CS_GPIO_Port, CS_Pin, GPIO_PIN_RESET)`
  - 修改后：`#define FONT_CS_0 FLASH_SPI_SelectF2()` / `#define FONT_CS_1 FLASH_SPI_Deselect()`
  - 修改前：`uint8_t SPI_ReadByte(void){ HAL_SPI_Receive(&hspi1,...); }` unconditional 定义
  - 修改后：包入 `#if (FONT_USE_HW_SPI == 1)`，默认由 `flash_spi.c` 提供同名同签名实现
- 影响范围：`http_server.c` 调用 `Read_One_Font/Read_One_Char`；`main.c` 调用 `Read_One_Font` 预热。
- 验证方式：`gcc -fsyntax-only` 通过；未上板验证。
- 遗留风险 / 待办：字库芯片型号未从源码证实（仅知使用标准 `0x03` 读命令 + 24 位地址）；GB2312 区位码到地址的映射沿用原工程，需上板确认。
- 关联记录：8、10、12

### [8] 新增两片 Flash 共用的软件 SPI 底层
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「两个FLASH使用的是同一套底层的SPI」
- 问题现象 / 需求描述：字库 Flash 与普通 Flash 共用 PC13(MOSI)/PC14(MISO)/PC15(SCK)，需要一套底层并互斥片选，避免两片同时驱动 MISO。
- 根本原因：原工程无共用 SPI 抽象；两片 Flash 的 CS 若同时有效会造成总线冲突。
- 改动位置：新增 `Core/Inc/flash_spi.h`、`Core/Src/flash_spi.c`
- 改动内容：
  - 新增 `FLASH_SPI_Init/SelectF1/SelectF2/Deselect`：选中 F2(PA15) 前先拉高 F1(PA12)，反之亦然。
  - 新增 `SPI_ReadByte/SPI_WriteByte`：模式 0 位操作（`SCK` 上升沿采样、下降沿移位），保留原函数名与签名。
  - 新增 `FONT_USE_HW_SPI` 宏：设为 1 时屏蔽本文件两个函数，改由 `Fontlib.c` 中的原硬件实现提供。
- 影响范围：`Fontlib.c`、`http_server.c` 间接依赖；不改变 W5500 使用的 SPI1(PA5/6/7)。
- 验证方式：`gcc -fsyntax-only` 通过；未上板验证时序。
- 遗留风险 / 待办：软件 SPI 速率由 HAL GPIO 翻转开销决定，未测量是否超过字库 Flash 的 `0x03` 读命令最高频率；`FONT_USE_HW_SPI=1` 分支未验证。
- 关联记录：7、9

### [9] 修正两片 Flash 片选初始电平并显式初始化
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：实现共用 SPI 时发现 `MX_GPIO_Init()` 将 F1_CS/F2_CS 均置为低电平
- 问题现象 / 需求描述：上电后两片 Flash 同时被选中，共用 MISO 可能总线冲突。
- 根本原因：`gpio.c` 中 `HAL_GPIO_WritePin(GPIOA, RST_Pin|CS_NET_Pin|LED_Pin|F1_CS_Pin|F2_CS_Pin, GPIO_PIN_RESET)` 把两个 CS 一起拉低。
- 改动位置：`Core/Src/gpio.c` 第 55–58 行；`Core/Src/main.c` `USER CODE BEGIN 2`
- 改动内容：
  - 修改前：`HAL_GPIO_WritePin(GPIOA, RST_Pin|CS_NET_Pin|LED_Pin|F1_CS_Pin|F2_CS_Pin, GPIO_PIN_RESET);`
  - 修改后：拆为 `RST|CS_NET|LED` 置 `RESET`，`F1_CS|F2_CS` 置 `SET`。
  - `main.c` 增加 `#include "flash_spi.h"` 与 `FLASH_SPI_Init();`
- 影响范围：字库 Flash、普通 Flash 的片选状态；不影响 W5500 的 CS_NET。
- 验证方式：`gcc -fsyntax-only` 通过；未上板测量 CS 电平。
- 遗留风险 / 待办：无
- 关联记录：8

### [10] HTTP 服务新增字模接口与网页黑白方格渲染
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「通过网页输入单个汉字，在网页中显示使用方格的黑和白显示出字形」
- 问题现象 / 需求描述：原测试页只显示状态，无汉字输入与字形显示能力。
- 根本原因：HTTP 服务无字模路由，页面无输入与渲染逻辑；浏览器输入为 UTF-8，而字库按 GB2312 区位码寻址。
- 改动位置：`Core/Src/http_server.c`（路由与页面、辅助函数 109 行、请求解析）
- 改动内容：
  - 新增路由 `GET /api/font?code=XXXX&size=N`：校验 GBK 码范围后调用 `Read_One_Font`（12x12/15x16/24x24/32x32）或 `Read_One_Char`（ASCII 8x16），返回 `{"code":...,"w":...,"h":...,"data":"十六进制点阵"}`。
  - 请求解析中分离 `?` 查询串；新增 `http_hex_digit/http_parse_code/http_font_response`。
  - 页面新增输入框、字号下拉、显示按钮；JS 用 `TextDecoder('gbk')` 穷举 0xA1A1–0xF7FE 将输入汉字转为 GBK 码，再 `fetch` 接口，按 `bytes[col*(h/8)+row/8] & (0x80>>(row%8))` 生成黑白方格。
- 影响范围：`http_server.c` 路由表；`/api/status` 与原测试页其余逻辑保留。
- 验证方式：`gcc -fsyntax-only` 通过；HTML/JS 字符串人工检查；未用浏览器实际验证渲染。
- 遗留风险 / 待办：依赖浏览器支持 `TextDecoder('gbk')`（Chrome/Edge/Firefox 支持）；点阵位序按参考工程 `DrawFontData` 的“列优先、MSB 在前”推导，若实际显示旋转 90° 需调整 JS 取位公式。
- 关联记录：7、12

### [11] Keil 工程新增 Font/Flash 源文件分组
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：新增 `.c` 文件后 Keil 未纳入编译。
- 问题现象 / 需求描述：`flash_spi.c`、`Fontlib.c` 不在工程中，无法链接。
- 根本原因：`NET_test.uvprojx` 未包含这两个文件路径。
- 改动位置：`MDK-ARM/NET_test.uvprojx`，`Groups` 末尾
- 改动内容：新增 `<Group>Font/Flash</Group>`，含 `../Core/Src/flash_spi.c` 与 `../Core/Src/Fontlib.c`；`word_stock.h`、`Fontlib.h`、`flash_spi.h` 位于已有包含路径 `../Core/Inc`。
- 影响范围：编译构建。
- 验证方式：PowerShell `[xml]` 解析通过（`XML OK`）；未在 Keil 中实际编译。
- 遗留风险 / 待办：`word_stock.h` 约 36 KB 常量，64 KB Flash 的 STM32F103C8 容量需实测确认。
- 关联记录：7、8

### [12] 增加字库首次读取预热
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：参考工程 `screen.c` 第 653–657 行注释「首次读取前空读一次，避免第一个字读出全 0xFF」
- 问题现象 / 需求描述：首次读字可能返回全 `0xFF`（空白字形）。
- 根本原因：字库 Flash 或读取状态机需要一次初始化读取。
- 改动位置：`Core/Src/main.c` `USER CODE BEGIN 2`
- 改动内容：
  - 修改前：仅 `FLASH_SPI_Init();`
  - 修改后：在其后增加 `{ uint8_t dummy_font[32]; (void)Read_One_Font(0xA1A1u, dummy_font, FONT_SIZE_15x16); }`，并增加 `#include "Fontlib.h"`。
- 影响范围：启动流程，增加一次 32 字节字库读取。
- 验证方式：`gcc -fsyntax-only` 通过；未上板验证首字是否正常。
- 遗留风险 / 待办：需上板确认首字显示。
- 关联记录：7、10

### [13] 新增工作日志文件并落盘历史记录
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户明确指令「对写入文件中，做好工作记录」（承接上一轮询问「你把日志文件写在哪里了？」）
- 问题现象 / 需求描述：此前 [1]–[12] 条日志仅输出在对话回复中，未落盘，无法跨轮次追溯。
- 根本原因：`AGENTS.md` 规则要求的是「本轮回复中产出工作日志条目」，未强制落盘文件；在用户明确要求前未创建文档文件。
- 改动位置：新增 `Core/WORKLOG.md`
- 改动内容：新建文件；按原模板完整写入 [1]–[12] 条记录，并保留编号、时间、类型、触发来源、问题现象/需求描述、根本原因、改动位置、改动内容、影响范围、验证方式、遗留风险/待办、关联记录全部字段；文件头声明编号连续与「记录修正」规则。
- 影响范围：仅新增日志文件；不改动任何源码或 Keil 工程文件。
- 验证方式：写入后读取文件确认内容存在；未做编译验证（纯文档）。
- 遗留风险 / 待办：文件路径为 `Core/WORKLOG.md`，若用户希望放在其他位置需再调整。
- 关联记录：1–12

### [14] 修复网页白屏：分块发送遇 SOCK_BUSY 提前退出
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户反馈「网页端没有显示连接失败，只是全部显示的一个白屏，没有显示异常，加载的圈圈一直转，ping 地址是可以通的」
- 问题现象 / 需求描述：浏览器能连上 W5500（ping 通、无连接失败），但页面全白且加载指示器持续旋转，说明 HTTP 响应未完整送达。
- 根本原因：`http_send()` 中 `send()` 返回 `SOCK_BUSY`（宏值为 0）时被 `<= 0` 判定为错误并 `break`。`socket.c` 的阻塞式 `send()` 在上一包 `Sn_IR_SENDOK` 未到时返回 `SOCK_BUSY=0`，并非真正错误；网页 `HTTP_PAGE` 超过单次 TX 缓冲需分多块发送，第一块发出后第二块即因 `SOCK_BUSY` 退出，导致只发了响应头、响应体未发出，浏览器按 `Content-Length` 一直等待剩余字节。
- 改动位置：`Core/Src/http_server.c`，`http_send()` 函数
- 改动内容：
  - 修改前：`if (send(HTTP_SOCKET, ..., chunk) <= 0) { break; } offset += chunk;`
  - 修改后：每块发送改为无限循环重试：`sent = send(...)`；`sent > 0` 则提交本块并 `offset += chunk`；`sent < 0` 视为真正错误直接返回；`sent == 0`（`SOCK_BUSY`）时等待 `Sn_IR_SENDOK` 后重试，累计 2000 ms 超时则返回。
- 影响范围：`http_send()` 的所有调用方（`http_respond()` 的响应头与响应体发送）；不改变路由、协议与字模接口。
- 验证方式：`gcc -fsyntax-only` 通过（未上板）；预期重新编译下载后网页可完整显示。
- 遗留风险 / 待办：未在真实硬件与浏览器中验证；若仍白屏，需进一步排查 `http_respond()` 末尾等待 `Sn_IR_SENDOK` 的逻辑或 TX 缓冲 2KB 的分块大小。
- 关联记录：3、10

### [15] 字库请求失败增加前端诊断信息
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户反馈「现在输入文字显示请求失败？是不是软件SPI引脚的初始化有问题」，并要求检查软件 SPI 引脚初始化
- 问题现象 / 需求描述：网页输入汉字后显示「请求失败」，无法判断是 HTTP 状态码、非 JSON 响应还是 SPI 读取问题。
- 根本原因：`http_server.c` 的 `HTTP_PAGE` 中 fetch 的 `.catch()` 固定输出「请求失败」，且不检查 `r.ok`、不解析非 JSON 响应，缺少定位依据。经检查 `main.h`/`gpio.c`/`stm32f1xx_hal_msp.c`，软件 SPI 引脚（PC13/PC14/PC15、F1_CS=PA12、F2_CS=PA15）初始化正确，`__HAL_AFIO_REMAP_SWJ_NOJTAG()` 已释放 PA15，排除 JTAG 占用导致片选失效。
- 改动位置：`Core/Src/http_server.c`，`HTTP_PAGE` 字符串中的 fetch 处理
- 改动内容：
  - 修改前：`.then(function(r){return r.json();}).then(function(d){...}).catch(function(){msg.textContent='请求失败';});`
  - 修改后：`.then(function(r){if(!r.ok)throw new Error('HTTP '+r.status);return r.text();}).then(function(t){var d;try{d=JSON.parse(t);}catch(e){msg.textContent='JSON错误: '+t.slice(0,60);return;}...}).catch(function(e){msg.textContent='请求失败: '+(e&&e.message?e.message:e);});`
- 影响范围：仅网页前端 JavaScript 的错误提示；不改变 `/api/font` 服务端逻辑、SPI 初始化或字模接口。
- 验证方式：`gcc -fsyntax-only` 通过（未上板）；预期重新编译下载后前端显示 HTTP 状态码或 JSON 错误片段。
- 遗留风险 / 待办：需用户访问 `http://192.168.97.138/api/font?code=D6D0&size=1` 并反馈返回内容，以确认是服务端响应问题还是前端渲染问题；SPI 读字库是否正确尚未在硬件验证。
- 关联记录：10、14

### [16] 修复字库 JSON 缺失闭合大括号导致前端解析失败
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户反馈 API 返回内容 `{"code":"D6D0","w":16,"h":16,"data":"01000100010001003FF8210821082108210821083FF821080100010001000100"`（结尾无 `}`）
- 问题现象 / 需求描述：网页输入汉字显示「请求失败」，但浏览器直接访问 `/api/font` 能拿到数据，说明服务端与软件 SPI 正常，问题在 JSON 格式本身。
- 根本原因：`http_font_response()` 构造 JSON 时，`snprintf` 写入前缀 `{"code":...,"data":"`，循环追加字模十六进制后，只追加了结尾双引号 `'\"'`，遗漏了闭合大括号 `'}'`，导致返回的是非法 JSON，`JSON.parse()` 抛异常进入 `.catch()`。
- 改动位置：`Core/Src/http_server.c`，`http_font_response()` 函数末尾（约第 282 行）
- 改动内容：
  - 修改前：`if (off < (sizeof(body) - 1u)) body[off++] = '\"'; body[off] = '\0';`
  - 修改后：`if ((off + 2u) < sizeof(body)) { body[off++] = '\"'; body[off++] = '}'; } body[off] = '\0';`
- 影响范围：`/api/font` 的 JSON 响应体；字模数据内容、前端渲染逻辑、SPI 读取均不变。
- 验证方式：`gcc -fsyntax-only` 通过（未上板）；用户返回的 `"data"` 内容经人工核对为"中"字列优先点阵（16列×2字节，每字节 MSB 在前），证明 `Read_One_Font` 与软件 SPI 工作正常；预期补齐 `}` 后前端可正常显示字形。
- 遗留风险 / 待办：未在真实硬件与浏览器验证最终渲染；若字形方向异常，再按记录 10 的取位公式调整。
- 关联记录：10、15

### [17] 修复汉字字形转置（行/列优先取位颠倒）
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户上传浏览器截图（输入"港"字、24x24）并反馈「现在字体的方向错误」
- 问题现象 / 需求描述：网页显示的汉字点阵沿对角线转置（横竖颠倒），字形不可辨认。
- 根本原因：前端 `HTTP_PAGE` 的 JS 按**列优先**取位 `bytes[c*bpc + floor(r/8)]` 与 `0x80>>(r%8)`，但字库返回的点阵实为**行优先**（每行 `ceil(w/8)` 字节，字节 MSB 对应最左列）。以记录 16 中"中"字数据复核：按行优先解读，行4=`0x3FF8` 为"口"顶边、行5–9=`0x2108` 为左右边、中间列竖线贯穿，正好构成"中"字；按列优先解读则得到转置图，与截图一致。
- 改动位置：`Core/Src/http_server.c`，`HTTP_PAGE` 字符串中的点阵渲染循环（约第 88–92 行）
- 改动内容：
  - 修改前：`var bpc=Math.ceil(d.h/8); ... var b=bytes[c*bpc+Math.floor(r/8)]; ... (b&(0x80>>(r%8)))`
  - 修改后：`var bpr=Math.ceil(d.w/8); ... var b=bytes[r*bpr+Math.floor(c/8)]; ... (b&(0x80>>(c%8)))`
- 影响范围：仅网页前端点阵取位；服务端字模数据、`/api/font` 接口、软件 SPI 读取均不变。
- 验证方式：`gcc -fsyntax-only` 通过（未上板）；以"中"字数据手工推演行优先取位可还原正确字形，作为逻辑依据。
- 遗留风险 / 待办：未在真实浏览器验证；若仍方向异常（如镜像/180°旋转），需再按截图调整取位公式。
- 关联记录：10、16、18

### [18] 记录修正：更正记录 10/16 中"列优先"的误判
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：记录修正
- 触发来源：记录 17 定位字形转置时发现此前对字模位序的判断有误
- 问题现象 / 需求描述：记录 10 与记录 16 中称字模为"列优先、MSB 在前"并据此写前端取位公式，该结论错误，导致字形转置缺陷（记录 17）。
- 根本原因：早期仅依据参考工程 `DrawFontData` 的变量命名推断位序，未用实际字模数据验证；记录 16 虽拿到"中"字数据，但仍误判为列优先。
- 改动位置：`Core/WORKLOG.md`（本记录本身，为新增条目，不覆盖历史条目）；对应代码修正见记录 17
- 改动内容：声明记录 10 的取位公式 `bytes[col*(h/8)+row/8]` 与记录 16 的"列优先点阵"判断均作废；正确位序为**行优先**：每行 `ceil(w/8)` 字节，字节 MSB 对应最左列，前端应按 `bytes[r*ceil(w/8)+floor(c/8)] & (0x80>>(c%8))` 取位。
- 影响范围：仅工作日志的结论更正；不改变任何历史条目内容，也不改变已落地的代码（代码以记录 17 为准）。
- 验证方式：以"中"字 32 字节数据手工推演，行优先取位还原出正确"中"字。
- 遗留风险 / 待办：无
- 关联记录：10、16、17

### [19] 新增 .gitignore 用于 GitHub 基础工程
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户需求「我现在想把这个测试的工程保存在github，你现在在这个工程生成一个基础工程，你取一个名字，做一个简洁，后面还会有变种的新功能」
- 问题现象 / 需求描述：当前 Keil 工程目录中混有 109 个编译产物（`.o/.crf/.d/.map/.hex` 等）与 J-Link 本地配置，若直接提交 GitHub 会纳入大量无需版本控制的二进制文件。
- 根本原因：工程此前未做 Git 版本控制准备，无忽略规则。
- 改动位置：新增 `/.gitignore`（工程根目录）
- 改动内容：新建文件，排除 Keil 编译产物（`*.o/*.d/*.crf/*.axf/*.hex/*.map/*.htm/*.lnp/*.sct/*.dep/*.lst/*.bak/*.tmp/*.log`、`MDK-ARM/NET_test/`、`MDK-ARM/DebugConfig/`）、J-Link 本地配置、Windows 与编辑器临时文件；保留 `*.uvprojx/*.uvoptx/*.ioc/.mxproject/RTE_Components.h/startup*.s` 等工程与源码文件。
- 影响范围：Git 版本控制行为；不影响编译与运行。
- 验证方式：`git ls-files --others --exclude-standard` 统计 940 个待提交文件（Core 35 + Drivers 897 + MDK-ARM 4 + 根目录 4），`git status --ignored --short` 确认 5 类产物目录/文件被忽略。
- 遗留风险 / 待办：未提交到 GitHub（未执行 `git commit`/`git push`，等待用户提供仓库地址）。
- 关联记录：20、21

### [20] 新增 README.md 作为基础工程说明
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：同记录 19（用户要求「取一个名字，做一个简洁」的基础工程）
- 问题现象 / 需求描述：工程缺少入口文档，后续变种使用者无法快速了解功能、引脚、编译与派生方式。
- 根本原因：原工程为测试现场逐步搭建，未编写说明文档。
- 改动位置：新增 `/README.md`（工程根目录）
- 改动内容：新建文件，取工程名 `STM32F103-W5500-WebFont`；包含功能概述、目录结构、硬件引脚表、编译与运行方法、网络参数位置、HTTP 接口路由、派生变种建议（独立模块文件、WORKLOG 新编号、Git 分支管理 base）。
- 影响范围：文档；不影响编译与运行。
- 验证方式：文件已写入并可由 `git status` 识别为待提交文件。
- 遗留风险 / 待办：工程名仅为文档命名，`NET_test.uvprojx` / `NET_test.ioc` 未改名（改名需同步 Keil 与 CubeMX 内部引用，风险高，本轮保持简洁未做）。
- 关联记录：19、21

### [21] 在工程根目录初始化 Git 仓库
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：同记录 19（用户要求「保存在 github」）
- 问题现象 / 需求描述：工程目录无 `.git`，无法进行版本控制与推送 GitHub。
- 根本原因：此前未初始化仓库。
- 改动位置：新增 `/.git/`（工程根目录，由 `git init` 生成）
- 改动内容：执行 `git init -q`，生成 Git 元数据目录；未配置 remote、未提交 commit。
- 影响范围：仅新增版本控制元数据；不改动任何源码或工程文件。
- 验证方式：`git status --short` 正常列出待提交文件；`git ls-files --others --exclude-standard` 统计 940 个文件。
- 遗留风险 / 待办：需用户提供 GitHub 仓库地址后执行 `git remote add origin <url>`、`git add .`、`git commit`、`git push -u origin main`；未执行提交。
- 关联记录：19、20

### [22] 配置 GitHub 远端并暂存全部工程文件
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户提供仓库地址「https://github.com/HiBO-074300/STM32F103-W5500-WebFont，你自己添加」
- 问题现象 / 需求描述：本地仓库已初始化但无远端，工程文件未暂存，无法推送 GitHub。
- 根本原因：记录 21 仅执行 `git init`，等待用户提供仓库地址。
- 改动位置：`.git/config`（新增 remote）、Git 暂存区
- 改动内容：执行 `git remote add origin https://github.com/HiBO-074300/STM32F103-W5500-WebFont.git`；执行 `git add .` 暂存 940 个文件。
- 影响范围：Git 元数据与暂存区；不改动源码内容。
- 验证方式：`git remote -v` 显示 origin 的 fetch/push 地址正确；`git diff --cached --name-only` 统计 940 个文件；6 个 ioLibrary 文件出现 LF→CRLF 警告（仅换行符提示，不影响内容）。
- 遗留风险 / 待办：无
- 关联记录：19、23

### [23] 创建基础版本初始提交
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：同记录 22（用户授权「你自己添加」）
- 问题现象 / 需求描述：暂存的 940 个文件尚未形成提交。
- 根本原因：新仓库无 commit。
- 改动位置：Git 提交历史
- 改动内容：执行 `git commit -m 'base: STM32F103-W5500-WebFont initial project'`，生成提交 `6f1707d`。
- 影响范围：Git 提交历史；不改动工作区文件。
- 验证方式：`git --no-pager log -1 --format='%h %s'` 显示 `6f1707d base: STM32F103-W5500-WebFont initial project`；`git status --short` 为空。
- 遗留风险 / 待办：无
- 关联记录：22、24

### [24] 推送 master 分支到 GitHub 并建立跟踪
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：同记录 22
- 问题现象 / 需求描述：本地提交未推送到远端，GitHub 仓库为空。
- 根本原因：未执行 push。
- 改动位置：GitHub 远端仓库 `HiBO-074300/STM32F103-W5500-WebFont` 的 `master` 分支
- 改动内容：执行 `git push -u origin master`，推送提交 `6f1707d`，建立 `master` 跟踪 `origin/master`。
- 影响范围：GitHub 远端仓库；不改变本地源码。
- 验证方式：`git push` 输出 `[new branch] master -> master` 与 `branch 'master' set up to track 'origin/master'`；`git rev-parse HEAD` 与 `git rev-parse origin/master` 均为 `6f1707d1ce9e2cc96fd0e3fb84b1b5136707c164`；`git status --short` 为空。PowerShell 将 git 进度输出（stderr）显示为 `RemoteException`，但退出码 0 且远端 HEAD 一致，推送成功。
- 遗留风险 / 待办：GitHub 仓库默认分支可能为 `main`，本工程推送分支为 `master`；如需以 `main` 为默认分支，需在 GitHub 网页端调整或本地重命名分支后重推。
- 关联记录：22、23

### [25] 补提交工作日志 22-24 使本地与远端同步
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：记录 22-24 写入 WORKLOG.md 发生在初始提交 `6f1707d` 之后，导致本地工作区比远端多出未提交改动
- 问题现象 / 需求描述：初始提交与推送完成后才写入记录 22-24，远端缺少这部分日志，本地工作区不干净。
- 根本原因：日志写入与 Git 提交推送存在先后顺序，非同一原子操作。
- 改动位置：`Core/WORKLOG.md`（记录 25 本身）；Git 提交历史与远端
- 改动内容：执行 `git add Core/WORKLOG.md`、`git commit -m 'docs: append worklog records 22-24'`、`git push origin master`，生成提交 `9fa0242`。
- 影响范围：仅文档同步与 Git 历史；源码不变。
- 验证方式：`git log` 显示 `9fa0242 docs: append worklog records 22-24`；`git rev-parse HEAD` 与 `git rev-parse origin/master` 均为 `9fa02424a6fddfece9389fb78b921e27d630c0e9`；`git status --short` 为空。
- 遗留风险 / 待办：无（记录 25 本身随下一次日志同步提交推送，形成收尾；避免无限递归，本条为最后一次日志同步记录）。
- 关联记录：23、24

### [26] 将基础工程本体移入 base/ 目录分层
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：用户「我觉得应该是不是在建一层目录」并确认目录名「base/」
- 问题现象 / 需求描述：仓库根目录直接摊开 Core/、Drivers/、MDK-ARM/ 等，后续变种功能会使顶层混乱，需将基础工程本体与仓库级内容/未来变种分离。
- 根本原因：初版 GitHub 基础工程采用扁平结构，未预留变种分层。
- 改动位置：`base/`（新建），原 `Core/`、`Drivers/`、`MDK-ARM/`、`NET_test.ioc`、`.mxproject` 移入其中；仓库根目录保留 `README.md`、`.gitignore`、`.git/`；新增 `variants/` 预留目录
- 改动内容：
  - 用 `git mv` 移动 `Drivers/`、`.mxproject`、`NET_test.ioc`；`Core/`、`MDK-ARM/` 因 IDE 工作区占用导致整目录 `git mv` 失败（Permission denied），改用临时脚本逐文件 `git mv`（35 个 Core 文件、7 个 MDK 文件）后删除脚本与空目录。
  - 更新 `.gitignore`：`MDK-ARM/...` → `base/MDK-ARM/...`。
  - 更新 `README.md`：目录结构改为 `base/` 分层，编译/源码路径加 `base/` 前缀，派生说明改为在 `variants/` 下创建变种。
  - 创建 `variants/` 预留目录（空目录，Git 不跟踪，需放 .gitkeep 才可提交）。
- 影响范围：仓库目录结构；Keil 工程内引用均为相对路径 `../Core/...`、`../Drivers/...`，移动后相对关系不变，已验证所有引用路径存在；**IDE 工作区路径 `.../NET_test/Core` 失效，需重新打开到 `.../NET_test/base/Core`**。
- 验证方式：`git status --short` 显示 938 个重命名；`base/Core` 35 文件、`base/MDK-ARM` 7 文件；`search_content` 确认 `.uvprojx` 的 IncludePath 与 FilePath 均为 `../Core/`、`../Drivers/` 且目标目录存在；`gcc -fsyntax-only` 未重跑（源码内容未变）。
- 遗留风险 / 待办：根目录残留空目录 `Core/`、`MDK-ARM/`（IDE 占用无法删除，空目录不被 Git 跟踪，不影响仓库）；`variants/` 为空未纳入版本控制；需在 Keil/CodeBuddy 重新打开工作区到 `base/Core`/`base/MDK-ARM` 验证编译。
- 关联记录：21、27

### [27] 提交并推送 base/ 目录重构到 GitHub
- 时间：2026-11-19 HH:mm（精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：记录 26 的目录重构需同步到远端
- 问题现象 / 需求描述：base/ 重构与记录 26 写入后，本地有未提交改动，远端仍为旧结构
- 根本原因：重构操作与提交推送分属不同步骤
- 改动位置：Git 提交历史与 GitHub 远端仓库
- 改动内容：执行 git add -A、git commit -m 'refactor: move base project into base/ directory'、git push origin master，生成提交 6aa1ad7
- 影响范围：仅 Git 历史与远端目录结构；源码内容不变
- 验证方式：git log 显示 6aa1ad7；本地与 origin/master 均为 6aa1ad729876ebd70daeb9988015a28109f2df14；git status 为空
- 遗留风险 / 待办：无
- 关联记录：26

### [28] 提交并推送 find_dev 开发版本备份到 GitHub
- 时间：2026-11-23 17:06
- 类型：配置调整
- 触发来源：用户「你现在帮我把工程备份一个版本到github之中。」
- 问题现象 / 需求描述：当前开发副本 `find_dev/` 尚未纳入版本控制，仓库中同时存在 `base/` 修改与根目录 `MDK-ARM/` 删除等未提交改动，需要将当前工程状态整体备份到 GitHub。
- 根本原因：上一轮重构提交 `6aa1ad7` 之后，`find_dev/` 作为新的开发副本被创建但未加入 Git，相关目录调整也未提交。
- 改动位置：`find_dev/Core/WORKLOG.md`（追加本条记录）、`.gitignore`；Git 暂存区、提交历史；GitHub 远端 `origin/master`
- 改动内容：
  - 在 `find_dev/Core/WORKLOG.md` 追加记录 28 及两份汇总表行。
  - `.gitignore` 增加 `find_dev/MDK-ARM/NET_test/`、`DebugConfig/`、`JLinkLog.txt`、`JLinkSettings.ini` 忽略规则，与 `base/` 保持一致，避免调试产物入库。
  - `git add -A` 纳入未跟踪的 `find_dev/` 及既有未提交改动（含 `base/` 修改、根目录 `MDK-ARM/` 删除与新增）。
  - `git commit` 生成备份版本提交，`git push origin master` 推送到 GitHub。
- 影响范围：Git 历史、GitHub 远端仓库；仓库顶层新增 `find_dev/` 目录；`.gitignore` 忽略规则扩展；不影响源码逻辑与 Keil 编译配置。
- 验证方式：`git log --oneline -3` 查看新提交；`git status --short` 应为空；`git rev-parse HEAD` 与 `git rev-parse origin/master` 一致。
- 遗留风险 / 待办：Keil 编译产物依据 `.gitignore` 全局规则排除，但 `.uvguix.HiBO` 为 Keil 用户界面配置，随备份纳入版本控制；未做硬件编译验证。
- 关联记录：27

### [29] 新增 UDP 设备发现上位机（局域网设备列表显示）
- 时间：2026-11-23 17:18
- 类型：功能新增
- 触发来源：用户「在上位机，发现设备的之后在列表中显示出局域网中的所有设备的列表。」
- 问题现象 / 需求描述：上位机需通过 UDP 广播发现局域网内所有设备，并在界面列表中集中显示各设备的名称、标识、IP、端口、工作模式、固件版本与状态；多设备时需靠识别信息避免混淆。
- 根本原因：工程此前只有嵌入式侧工程，无任何上位机代码；设备发现与列表展示功能缺失。
- 改动位置：`find_dev/host/device_finder.py`（新建）；`find_dev/Core/WORKLOG.md`（追加本条记录及汇总表行）
- 改动内容：
  - 新建 `find_dev/host/device_finder.py`：基于 Python3 标准库 tkinter 实现 GUI，无需第三方依赖。
  - 定义协议：26 字节头（`>4sBBI6s6sHH`）+ 2 字节累加和 + payload；`DISCOVER=1`、`REPLY=2`；`target/src` 为 6 字节 MAC（`FF*6` 为广播），`session` 用于请求/应答配对；`REPLY` payload 为 `>32s4sHBHB`。
  - `build_frame/parse_frame` 完成组包、magic+version 校验、长度校验与校验和校验。
  - UDP socket 绑定临时端口并开启 `SO_BROADCAST`，启动时及每 3 秒（可切换）向 `255.255.255.255:50000` 广播 `DISCOVER`；接收线程解析 `REPLY` 后经 `queue` 送主线程，按 `src` MAC 去重更新字典并刷新 Treeview 列表。
  - 状态栏显示设备数量与更新时间；超过 10 秒未响应的设备自动移除；提供「发现设备」「清空」操作与端口输入。
- 影响范围：新增独立上位机脚本，不影响嵌入式固件、`base/` 与 Keil 工程；仅依赖 Python 3.11 与 tkinter。
- 验证方式：`python --version` 为 3.11.5；`python -m py_compile find_dev/host/device_finder.py` 输出 `SYNTAX_OK`；未启动 GUI 与真实设备联调（当前无配套设备端 UDP 发现应答实现）。
- 遗留风险 / 待办：设备端尚未实现 `DISCOVER`/`REPLY` 协议，当前列表在无应答时为空；下一轮需实现 W5500 侧 UDP 发现应答与参数配置命令处理，并做端到端联调；`python -m py_compile` 在 `find_dev/host/__pycache__/` 生成的 `.pyc` 缓存清理命令未获审批通过，提交前需手动删除或在 `.gitignore` 中排除 `__pycache__/`、`*.pyc`。
- 关联记录：无

### [30] 固件侧实现 UDP 发现监听与 REPLY 应答
- 时间：2026-11-24 10:30
- 类型：功能新增
- 触发来源：用户「需要在单片机程序去回应这个程序。」
- 问题现象 / 需求描述：记录 29 已完成上位机广播发现，但设备端没有监听与应答，上位机列表恒为空；需让单片机监听 UDP 发现广播并回 REPLY，与上位机打通。
- 根本原因：固件此前只有 socket0 的 TCP HTTP 服务（记录 2/3），未使用 W5500 其余 socket 建立 UDP 监听，缺少发现协议设备端实现。
- 改动位置：`find_dev/Core/Inc/discovery.h`（新建）、`find_dev/Core/Src/discovery.c`（新建）、`find_dev/Core/Src/main.c`（接入初始化与轮询）、`find_dev/MDK-ARM/NET_test.uvprojx`（新增源文件条目）、`find_dev/Core/WORKLOG.md`（本条记录及汇总表行）
- 改动内容：
  - 新增 `discovery.c/.h`：使用 socket1、`Sn_MR_UDP`、端口 50000；`discovery_poll()` 状态机在 `SOCK_CLOSED` 时 `socket()` 打开、`SOCK_UDP` 时按 `getSn_RX_RSR()` 取数据、`recvfrom()` 接收 5 参数版本，解析校验后 `sendto()` 单播应答到上位机源 IP/端口。
  - 协议与上位机一致（大端）：`DVID` magic + 版本 1 + 类型 + session[4] + target[6] + src[6] + seq[2] + plen[2] + 累加和 2 字节；DISCOVER(1) 请求，REPLY(2) 应答 payload 42 字节含设备名/IP/端口/mode/fw/status。
  - 校验：magic、版本、类型、长度（28+plen）、target（广播 FF*6 或本机 MAC）、累加和；session/seq 原样回传，target 填请求方标识，src 填本机 MAC `NET_MAC_ADDR`。
  - `main.c`：USER CODE Includes 加 `discovery.h`；初始化段在 `http_server_init()` 后加 `discovery_init()`；while 循环在 `http_server_poll()` 后加 `discovery_poll()`。
  - Keil `NET_test.uvprojx`：在 `Application/User/Core` 分组增加 `discovery.c`（`../Core/Src/discovery.c`）。
- 影响范围：新增 socket1 UDP 监听，与 HTTP socket0 并存；不改动网络参数、HTTP 逻辑与字库模块；需在 Keil 重新编译下载固件。
- 验证方式：Python 复现固件组包逻辑，构造 28 字节 DISCOVER，校验解析通过；生成 70 字节 REPLY 经上位机 `device_finder.parse_frame()` 解析成功，字段为 NAME=`STM32F103-W5500-WebFont`、IP=`192.168.97.138`、PORT=80、MODE=1、FW=0x0100、STATUS=0、session/seq 原样回传。自检中发现并修复 REPLY payload 少写 1 字节状态字段的缺陷（补 `DEV_STATUS_OK` 后长度 41→42）。未在 Keil/硬件编译运行验证。
- 遗留风险 / 待办：未做 Keil 编译与实板上电联调，需确认 W5500 广播包是否被正确接收（未设置 `SF_BROAD_BLOCK`，默认允许广播）；仅实现发现应答，参数配置 `SET`/`ACK` 尚未实现；`ST`/`FW` 为固定值，未接入实际配置存储。
- 关联记录：29

### [31] 新增 LED 三态诊断指示，定位广播发现链路问题
- 时间：2026-11-24 11:00
- 类型：功能新增
- 触发来源：用户连续追问「是不是因为 w5500 芯片的配置中没有开启接收广播的功能」「是不是因为单片机无法接收网络中的广播」，并确认「有一个LED可以当做显示状态」。
- 问题现象 / 需求描述：UDP 发现应答下发后上位机列表仍可能为空，无法区分是广播未到达 W5500、到达但校验失败、还是应答未发出；需用现有 LED 做可视化诊断。
- 根本原因：链路（广播到达 → 解析 → REPLY）中任一环断裂现象相同，缺少可观测手段；且 `main.c` 原用 INT 网络事件翻转同一 LED，无法反映发现协议状态。
- 改动位置：`find_dev/Core/Src/discovery.c`（LED 状态机）、`find_dev/Core/Src/main.c`（移除 INT 事件翻转 LED）、`find_dev/Core/WORKLOG.md`（本条及汇总表行）
- 改动内容：
  - `discovery.c` 增加 `main.h` 引用，新增 LED 状态机（非阻塞，`HAL_GetTick` 驱动）：心跳 1s 翻转（程序在跑）、收到任意 UDP 包快闪 100ms 持续 600ms（广播到达但校验失败）、REPLY 发送成功常亮 1s（链路全通）；事件态结束自动回心跳。
  - `discovery_poll()` 开头调用 `discovery_led_poll()`；`recvfrom` 成功后调 `discovery_led_rx()`；`sendto` 返回 >0 调 `discovery_led_reply()`。
  - 附带改动：`main.c` 主循环移除 `w5500_int_event_take()` 为真时的 `HAL_GPIO_TogglePin(LED, ...)`，改为 `(void)w5500_int_event_take()` 仅清标志，避免 INT 网络事件翻转 LED 覆盖诊断指示。
- 影响范围：仅改变 PA8 LED 的指示含义（由通用网络活动改为发现诊断）；不影响 HTTP、字库、网络参数；`w5500_int_event_take` 清除标志的副作用保留。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB`（含 HAL/CMSIS 头路径）检查 `discovery.c` 通过，EXIT=0；仅有 CMSIS `core_cm3.h` 原有 64 位主机指针 cast 警告，与本次改动无关。未做硬件编译运行验证。
- 遗留风险 / 待办：需 Keil 编译下载后实地观察 LED 三态；快闪仅表示「收到 UDP 包但校验失败」，不区分具体校验项；常亮 1s 为固定时长，不可配置。
- 关联记录：30

### [32] 修复多网卡环境下 UDP 广播走错网卡
- 时间：2026-11-24 11:30
- 类型：缺陷修复
- 触发来源：用户「python程序的广播我发现广播出去没有数据，自己都收不到」。
- 问题现象 / 需求描述：上位机广播发出后设备及手机均无反应，用户怀疑广播未真正发出。
- 根本原因：PC 存在 5 个网卡（`以太网 192.168.97.122`、`OrayBoxVpnEnt 172.16.1.247`、VMware×2、`169.254.x`），`255.255.255.255` 全局广播经默认路由从 VPN 网卡 `172.16.1.247` 发出，未走连接设备的 `192.168.97.122`，广播到不了 `192.168.97.138`。本机自测（绑定 `0.0.0.0`）确认源 IP 为 `172.16.1.247`，广播功能本身正常，是出口网卡选错。
- 改动位置：`find_dev/host/device_finder.py`（广播地址常量、socket 绑定、状态提示）；`find_dev/Core/WORKLOG.md`（本条及汇总表行）
- 改动内容：
  - 广播目标 `255.255.255.255` → 定向广播 `192.168.97.255`（设备网段），强制走正确网段。
  - 修改前：`self.sock.bind(('0.0.0.0', 0))` → 修改后：`self.sock.bind((BIND_IP, 0))`，`BIND_IP='192.168.97.122'`（设备所在网卡）；新增 `BIND_IP` 常量并提供改为 `0.0.0.0` 的注释说明。
  - 状态栏提示由 `已广播发现请求 → {ip}:{port}` → `已广播 → {ip}:{port} (网卡 {BIND_IP})`，便于确认出口网卡。
- 影响范围：仅上位机脚本；若用户网卡 IP 不是 `192.168.97.122`，需自行修改 `BIND_IP`；不影响固件与协议。
- 验证方式：`python -m py_compile` 输出 `SYNTAX_OK`；本机自测绑定 `192.168.97.122` 后 `BOUND ('192.168.97.122', 53040)`、`SEND_OK 7`，确认定向广播从正确网卡发出。未与真实设备联调。
- 遗留风险 / 待办：`BIND_IP` 硬编码为本机当前网卡 IP，换网络/换 PC 需改常数；路由器若开启 AP 隔离，定向广播仍可能不通；手机端纯监听仍收不到单播 REPLY（设计如此）。
- 关联记录：29、31

### [33] 增加通过 UDP 配置设备 IP 地址的功能
- 时间：2026-11-24 12:00
- 类型：功能新增
- 触发来源：用户「在python中增加修改IP地址的功能，」
- 问题现象 / 需求描述：上位机发现设备后，需选中设备并修改其 IP 地址；设备端需实际写入 W5500 并回确认，避免多设备配置混乱。
- 根本原因：此前协议只定义 DISCOVER/REPLY，未实现 SET/ACK 的配置下发与应答链路。
- 改动位置：`find_dev/host/device_finder.py`（SET/ACK 协议、配置 UI、选择与结果处理）；`find_dev/Core/Src/discovery.c`（SET 解析、setSIPR 写 IP、ACK 构造）；`find_dev/Core/WORKLOG.md`（本条及汇总表行）
- 改动内容：
  - 协议扩展：新增 `MSG_SET=3`、`MSG_ACK=4`；SET payload 为新 IP[4]，ACK payload 为结果码[1]（0=成功）；头部（magic/version/session/target/src/seq/校验）沿用既有格式。
  - 上位机：新增配置栏（新 IP 输入框 + 「写入 IP」按钮 + 选中目标提示）；Treeview 选中设备时自动回填其当前 IP；`set_device_ip()` 以目标设备 MAC 填 target 单播 SET；`_recv` 接收 REPLY/ACK 并按类型分派；`_on_ack()` 校验 session 与 src MAC 匹配后显示成功/失败；新增 `pending_set` 状态。
  - 固件：`s_ip` 由 const 改为可写；`discovery_parse()` 改为通用解析，返回消息类型，SET 强制 target 精确匹配本机 MAC（防误配置）且 payload 长度必须为 4；新增 `discovery_build_ack()` 与 `discovery_apply_ip()`（调用 `setSIPR` 写 W5500 并更新 s_ip）；`discovery_poll()` 按类型分派，DISCOVER 回 REPLY，SET 先回 ACK 再应用新 IP。
- 影响范围：协议新增两种消息类型，与旧 DISCOVER/REPLY 兼容；固件 REPLAY 回报当前 IP（改后为新的）；HTTP/字库不受影响；需在 Keil 重新编译下载固件。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 检查 `discovery.c` 通过（FW_EXIT=0，仅 CMSIS 原有指针 cast 警告）；`python -m py_compile` 通过（PY_EXIT=0）；协议自测：构造 32 字节 SET，固件侧解析条件（类型/plen/校验/target）全满足，新 IP `192.168.97.139` 正确；模拟 ACK 29 字节经上位机 `parse_frame()` 解析成功（类型4、session `0xAABBCCDD`、结果0）。未与真实设备联调。
- 遗留风险 / 待办：新 IP 未持久化到 Flash，掉电恢复编译期默认 IP；ACK 先于 `setSIPR` 发送，若写寄存器失败仍会误报成功（当前 setSIPR 无返回检查）；改 IP 后上位机 `BIND_IP`/广播地址若不在新网段需相应调整；配置仅支持 IP，掩码/网关未开放修改。
- 关联记录：29、32

### [34] 上位机重构为左右分栏界面并增加设备详情与配置项预留
- 时间：2026-11-24 12:20
- 类型：功能新增
- 触发来源：用户「我想点击之后进行对应的列表中的选项，在侧面显示具体的信息现在只有IP地址的选项，其实应该有静态和动态的IP选项。后面应该是还有其他的内容先预留出来，你也不用自己补充内容。」
- 问题现象 / 需求描述：上位机列表点击设备后无详情展示；配置项只有 IP 地址，需增加静态/动态 IP 选项，并预留其他配置位置（不填充内容）。
- 根本原因：原界面为单栏布局，选中设备仅在工具栏提示 MAC@IP，无详情面板；配置项只有 IP 输入框。
- 改动位置：`find_dev/host/device_finder.py`（仅此文件）；`find_dev/Core/WORKLOG.md`（本条及汇总表行）
- 改动内容：
  - 窗口尺寸 `920x430` → `1120x520`；布局改为左右分栏：左=设备列表 Treeview，右=详情面板（固定宽 330）。
  - 右侧详情区（`LabelFrame 设备详情`）：以 grid 展示名称/MAC/IP/端口/工作模式/固件/状态/最后响应，值只读，由 `detail_vars` 驱动。
  - 右侧配置区（`LabelFrame 参数配置`）：新增「IP 模式」下拉（静态/动态，只读选择）、新 IP 输入框、写入配置按钮；新增 ` reserve` 空白 `LabelFrame 其他配置（预留）`，不填任何内容。
  - 交互：`_on_select` 点击列表调用 `_show_detail(mac)` 回填详情与新 IP；`_render` 刷新后按 `selected_mac` 恢复选中并回填；设备离线时清空详情。
  - `set_device_ip` 改为使用 `selected_mac` 和 `devices[mac]['ip']` 作为目标；选择「动态」时提示「动态 IP(DHCP) 固件暂未实现，当前仅支持静态写入」，不改变协议。
- 影响范围：仅界面与本地交互逻辑，不改 SET/ACK 协议与固件；静态 IP 写入行为不变；动态 IP 为界面占位、未实现功能。
- 验证方式：`python -m py_compile` 输出 `SYNTAX_OK`；检查 `App` 具备 `_show_detail`/`_on_select` 方法，源码含静态/动态与预留标识。未启动 GUI 做人工点击验证（无显示环境）。
- 遗留风险 / 待办：动态 IP(DHCP) 仅界面选项，固件未实现；预留区为空占位，后续需按需求填充；未做 GUI 实际运行验证；`__pycache__` 缓存仍未清理（工具边界限制）。
- 关联记录：33

### [35] 广播地址改回有限广播并增加网卡选择
- 时间：2026-11-24 12:40
- 类型：功能新增
- 触发来源：用户「广播的地址能不能改一下，使用ff.ff.ff.ff，支持选择网卡。」
- 问题现象 / 需求描述：此前为规避多网卡走错网卡问题改用定向广播 `192.168.97.255` 并硬编码网卡；用户要求改回有限广播 `255.255.255.255`（ff.ff.ff.ff）并允许界面选择出口网卡。
- 根本原因：定向广播+硬编码网卡缺乏灵活性；绑定具体网卡后有限广播的出口由绑定地址决定，可同时满足两点。
- 改动位置：`find_dev/host/device_finder.py`（常量、网卡枚举函数、socket 初始化、网卡下拉与切换、状态提示）；`find_dev/Core/WORKLOG.md`（本条及汇总表行）
- 改动内容：
  - `BROADCAST_IP` `192.168.97.255` → `255.255.255.255`；`BIND_IP` 保留为初始绑定地址 `192.168.97.122`。
  - 新增 `list_local_ips()`：用 `socket.getaddrinfo(gethostname(), AF_INET)` 枚举本机 IPv4（排除 127.x），并加入 `0.0.0.0`（系统自动）。
  - `__init__`：新增 `self.local_ips`/`self.bind_ip`，改由 `_open_socket()` 建立 socket 并绑定 `self.bind_ip`（不再直接用常量绑定）。
  - 新增 `_open_socket()`（建 socket + 开广播 + 绑定 + 启动接收线程）与 `_on_nic_change()`（关闭旧 socket → 更新 bind_ip → 重开 socket → 提示并重新发现）。
  - 工具栏「端口」后新增「网卡」下拉框（`<<ComboboxSelected>>` 绑定切换）；状态提示中的网卡名改为 `self.bind_ip`。
- 影响范围：仅上位机；广播目标与出口网卡可运行时切换；协议与固件不变；`0.0.0.0` 选项由系统自动选网卡（可能走默认路由）。
- 验证方式：`python -m py_compile` 输出 `SYNTAX_OK`；枚举得到 `['0.0.0.0','172.16.1.247','192.168.5.1','192.168.71.1','192.168.97.122']`；逐个绑定非 0 网卡向 `255.255.255.255:50000` 发送均 `SEND_OK`，源地址与绑定 IP 一致，确认有限广播从所选网卡发出。未启动 GUI 验证下拉切换交互（无显示环境）。
- 遗留风险 / 待办：`getaddrinfo(gethostname())` 未列出 `169.254.x` 自动地址（如设备接在该网段需手动改 `BIND_IP`）；选 `0.0.0.0` 仍可能走默认路由导致广播不到设备；切换网卡后旧接收线程随旧 socket 关闭自然退出，未显式 join；未做实板联调。
- 关联记录：32、34

### [36] 修复改 IP 后再次配置失效（SET 改广播下发并即时同步）
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户需求原文摘要「为什么网络修改不了，增加上修改子网掩码的功能，和DHCP的功能，单片机和上位机同步。」
- 问题现象 / 需求描述：首次写入 IP 后再次点「写入配置」无响应；界面仍显示旧地址，用户感知为网络参数改不了。
- 根本原因：上位机 `set_device_ip()` 用 `d['ip']`（上次 REPLY 缓存的旧地址）单播下发 SET；IP/掩码变更后该地址失效，SET 到不了设备；ACK 后仅提示「下一次发现将显示新地址」，未更新本地缓存，界面看不到变化。
- 改动位置：`find_dev/host/device_finder.py` 的 `set_device_ip()`（310-345 行）、`_on_ack()`（377-403 行）
- 改动内容：`self.sock.sendto(frame, (d['ip'], DEFAULT_PORT))` → `self.sock.sendto(frame, (BROADCAST_IP, DEFAULT_PORT))`（仍按 target MAC 精确匹配，只有目标设备应用）；新增 `self.pending_params` 缓存本次下发的 ip/sn/gw/模式，ACK 成功后立即写回 `self.devices[mac]`、刷新详情并调用 `discover()` 复核实际状态；删除「动态 IP 固件暂未实现」的提前返回。
- 影响范围：上位机 SET 下发与 ACK 处理；固件 `discovery_parse()` 的 target MAC 校验逻辑不变；帧结构与校验算法不变。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；协议自测输出 `PROTOCOL_OK set=13 reply=51`；未启动 GUI 与实板联调。
- 遗留风险 / 待办：广播 SET 同网段所有设备都会收到并按 target MAC 过滤，若两台设备 MAC 配置成相同会同时被改；未做实板验证。
- 关联记录：33、38、39

### [37] 新增固件统一网络配置模块与轻量 DHCP 客户端
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「增加上修改子网掩码的功能，和DHCP的功能，单片机和上位机同步。」
- 问题现象 / 需求描述：原固件只有 `s_ip[4]` 与 `setSIPR()`，掩码/网关无写入路径，`wizchip_conf.h` 虽有 `NETINFO_DHCP` 枚举但工程无 `dhcp.h/c`，DHCP 无法工作；网络状态散落在多处，无法与上位机同步。
- 根本原因：缺少统一的网络参数状态源，且缺少 DHCP 客户端实现。
- 改动位置：新增 `Core/Inc/netcfg.h`、`Core/Src/netcfg.c`；修改 `Core/Src/main.c`（include、初始化、主循环）
- 改动内容：
  - 新增 `netcfg_t`（mode/status/ip/sn/gw/dns）与 `netcfg_init()`、`netcfg_poll()`、`netcfg_get()`、`netcfg_apply()`；REPLY/HTTP/JSON 统一从 `netcfg_get()` 读取。
  - `netcfg_apply(NETCFG_MODE_STATIC)` 调用 `setSIPR()/setSUBR()/setGAR()` 写入真实寄存器；`NETCFG_MODE_DHCP` 先保存静态回退参数、把 SIPR 置 0 并启动 DHCP。
  - 新增 socket2  UDP/68 的轻量 DHCP DORA 状态机（DISCOVER→OFFER→REQUEST→ACK），校验 magic cookie 与 xid，解析 option 1/3/54，成功后写入 IP/掩码/网关；4s 超时重试 3 次，失败置 `NETCFG_ST_DHCP_FAIL`，允许上位机重新下发静态参数恢复。
  - `main.c`：新增 `#include "netcfg.h"`、`netcfg_init()`（位于 `w5500_port_init()` 之后）、主循环 `netcfg_poll()`。
- 影响范围：固件网络初始化流程、主循环、REPLY/HTTP 状态来源；占用 socket2 与 UDP 68 端口；HTTP socket0、发现 socket1 不受影响。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 检查 `netcfg.c`/`main.c` 退出码 0（仅 CMSIS 头文件既有指针宽度警告）；未上板验证 DHCP 交互。
- 遗留风险 / 待办：未实现租约续租（T1/T2）与 option 6 DNS 解析，绑定后不再续租；DHCP 未获取成功时 IP 为 0.0.0.0，需靠广播 REPLY/SET 恢复；未做实板 DHCP 服务器联调。
- 关联记录：38、39、40、41

### [38] 协议扩展：REPLY 回报掩码/网关/DHCP，SET 携带完整网络参数
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「增加上修改子网掩码的功能，和DHCP的功能，单片机和上位机同步。」
- 问题现象 / 需求描述：REPLY payload 仅 42B（无掩码/网关/DHCP），SET 仅 4B IP，上位机无法获知或下发完整网络状态。
- 根本原因：协议字段不足，且固件没有可用的状态源（见记录 37）。
- 改动位置：`Core/Src/discovery.c`（文件头协议注释、宏定义、`discovery_parse()`、`discovery_build_reply()`、`discovery_apply_net()`、`discovery_poll()`）、`Core/Inc/discovery.h`（注释）
- 改动内容：
  - REPLY payload 42B → 51B：保留前 42B 格式不变，末尾追加 `sn[4] gw[4] dhcp[1]`；`DISC_REPLY_PAYLOAD = 51`，校验和覆盖长度同步；固件版本 `0x0100` → `0x0101`。
  - SET payload 兼容两种长度：`4B ip[4]`（旧格式，沿用当前掩码/网关/模式）与 `13B dhcp[1] ip[4] sn[4] gw[4]`（新格式）；`discovery_parse()` 两种 plen 均接受，target 仍必须精确匹配本机 MAC。
  - `discovery_apply_ip()` → `discovery_apply_net()`：由只写 `setSIPR()` 改为按模式调用 `netcfg_apply()` 统一写入 IP/掩码/网关或启动 DHCP。
  - ACK 仍在应用参数前发出（DHCP 切换会把 SIPR 置 0，先回 ACK 保证能送达），随后应用参数并触发 LED 常亮。
- 影响范围：固件发现协议；旧上位机读前 42B 仍可用；新上位机按 51B 解析；`w5500.h` 不再被 discovery.c 直接包含。
- 验证方式：`gcc -fsyntax-only` 通过；Python 协议自测同时构造 13B SET、51B REPLY 与旧版 42B REPLY，三者 `parse_frame()` 均通过，输出 `PROTOCOL_OK set=13 reply=51`。
- 遗留风险 / 待办：ACK 表示「命令已接受」而非「参数已生效」，实际生效状态需靠 ACK 后重新发现确认；未做实板联调。
- 关联记录：33、36、37、39

### [39] 上位机增加掩码/网关/DHCP 配置并同步显示网络状态
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「点击之后进行对应的列表中的选项，在侧面显示具体的信息……应该有静态和动态的IP选项……增加上修改子网掩码的功能，和DHCP的功能，单片机和上位机同步。」
- 问题现象 / 需求描述：右侧详情只有 IP 等基础字段；配置区只有「新 IP」和静态/动态下拉，动态选项点击后提示未实现；其他配置区保持留空。
- 根本原因：UI 与协议都未覆盖掩码/网关/DHCP 字段，且未消费 REPLY 扩展数据。
- 改动位置：`find_dev/host/device_finder.py`（协议常量、`__init__`、`_build_ui()`、`_show_detail()`、`set_device_ip()`、`_on_reply()`、`_on_ack()`）
- 改动内容：
  - 新增 `REPLY_EXT_FMT='>4s4sB'`（9B）与 `REPLY_EXT_LEN`；`DHCP_TEXT={0:'静态',1:'动态(DHCP)'}`；`STATUS_TEXT` 扩展 DHCP 获取中/失败文案；固件版本解析沿用 `v1.1`。
  - 详情区新增「子网掩码/网关/IP 模式」三个只读字段；配置区新增「子网掩码」「网关」输入框，IP 模式下拉值改为 `('静态','动态(DHCP)')`，保留「其他配置（预留）」空白区不变。
  - `_on_reply()` 按 51B 解析扩展字段并写入 `self.devices[mac]`；选中设备时只刷新只读详情（`sync_inputs=False`），避免自动发现覆盖用户正在编辑的输入。
  - `set_device_ip()` 组装 `dhcp[1]+ip[4]+sn[4]+gw[4]` 13B payload，空输入框回退到设备当前值；`_on_ack()` 成功后立即更新缓存、详情并重新发现。
- 影响范围：上位机 GUI 布局与 REPLY/SET 编解码；协议扩展见记录 38；网卡选择与广播地址保持不变。
- 验证方式：`python -m py_compile` 退出码 0；协议自测通过；未启动 GUI 验证交互（无显示环境）。
- 遗留风险 / 待办：basedpyright 在 `list_local_ips()` 的 `info[4][0]` 上报 2 个既有类型错误（运行期实际为 str），非本次改动引入，未处理；未做实板联调。
- 关联记录：34、36、37、38

### [40] HTTP 页面与 JSON 接口改为读取当前网络参数
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户需求「单片机和上位机同步。」
- 问题现象 / 需求描述：HTTP 测试页表格写死 `192.168.97.138`，`/api/status` 同样返回硬编码 IP；改 IP/掩码后网页仍显示旧地址，与上位机、固件实际状态不一致。
- 根本原因：网页与状态接口使用编译期常量而非运行时网络配置。
- 改动位置：`Core/Src/http_server.c`（文件头注释、`HTTP_PAGE` 表格与 `refresh()`、`http_handle_request()` 的 `/api/status` 分支）
- 改动内容：
  - 表格首行由固定 IP 改为 `<td id='ip'>`，新增掩码/网关/IP 模式三行；`refresh()` 从 JSON 读取 `ip/sn/gw/dhcp` 并填充。
  - `/api/status` 由 `{"ip":"192.168.97.138",...}` 改为从 `netcfg_get()` 动态格式化 `%u.%u.%u.%u` 的 ip/sn/gw 及 `dhcp`/`status` 字段；`body[128]` 扩为 `body[256]`。
- 影响范围：HTTP 状态接口字段新增（旧字段 `requests/uptime/link` 保留）；依赖 `netcfg.h`；网页地址随配置变化。
- 验证方式：`gcc -fsyntax-only` 通过；未启动设备用浏览器验证页面渲染。
- 遗留风险 / 待办：`/api/status` 未输出 DNS；未做实板浏览器验证。
- 关联记录：37、38

### [41] Keil 工程加入 netcfg.c 源文件
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：新增 `netcfg.c` 后需让 Keil 参与编译。
- 问题现象 / 需求描述：新增固件源文件未加入 `.uvprojx`，Keil 构建会缺少 `netcfg_init()/netcfg_poll()` 定义导致链接失败。
- 根本原因：Keil 工程文件需显式列出源文件。
- 改动位置：`MDK-ARM/NET_test.uvprojx` 的 `Network/W5500` 分组（527 行附近）
- 改动内容：在 `w5500_port.c` 之后新增 `<FileName>netcfg.c</FileName>` 与 `<FilePath>../Core/Src/netcfg.c</FilePath>` 条目。
- 影响范围：Keil 构建输入；不影响已有分组与头文件路径。
- 验证方式：文本检查 XML 结构与既有条目一致；未运行 Keil 完整构建（本机无 Keil 环境）。
- 遗留风险 / 待办：未做 Keil 全量编译与烧录验证。
- 关联记录：37

### [42] 设备列表改为常驻，不再按超时自动消失
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：用户需求「上位机中的列表的会自己消失，在单次扫描中的就一直保持着设备的列表，方便进行修改。」
- 问题现象 / 需求描述：扫描到的设备约 10 秒后从列表自动消失，用户还没来得及选中修改配置就找不到设备。
- 根本原因：`_poll()` 每轮（3 秒）按 `now - d['ts'] > STALE_SEC`（`STALE_SEC = 10`）删除超过 10 秒未回 REPLY 的设备；设备在“自动发现”关闭或临时无响应时即被清除。
- 改动位置：`find_dev/host/device_finder.py`（常量区、`_poll()`、`_on_reply()`）
- 改动内容：
  - 删除 `STALE_SEC = 10` 常量。
  - `_poll()` 删除 `stale = [...]`、`for mac in stale: del self.devices[mac]`、`if stale: self._render()` 整段；保留每 3 秒的队列消费、自动发现与定时调度。
  - `_on_reply()` 删除不再使用的 `'ts': time.time()` 字段；`'last'`（最后响应时间）保留用于显示。
  - 设备现在只在用户点击「清空」时移除；关闭「自动(3s)」后即为单次扫描结果的固定列表。
- 影响范围：仅上位机设备列表生命周期；REPLY/SET/ACK 协议与固件无变化；自动发现开启时仍会刷新已存在设备的信息（含 IP/掩码/DHCP），但不再删除。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；全文搜索 `STALE_SEC`、`['ts']`、`'ts':` 均为 0 处残留；未启动 GUI 验证交互（无显示环境）。
- 遗留风险 / 待办：设备离线或改 IP 后旧条目会一直保留，需用户手动「清空」或重新发现覆盖；未做 GUI 实机验证。
- 关联记录：29、36、39

### [43] 固件协议升级 v2：CRC16 校验与全广播应答
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户选择「全广播 + CRC16（按上面 4 步改，协议升 v2）」
- 问题现象 / 需求描述：v1 用 16 位累加和检错能力弱；设备 REPLY/ACK 单播，掩码配错时上位机收不到，无法救砖；需要双方全广播并升级校验。
- 根本原因：累加和对多位错误漏检；单播回包依赖正确的 IP/掩码路由。
- 改动位置：`Core/Src/discovery.c`（文件头协议注释、版本宏、静态状态、校验函数、`discovery_parse()`、`discovery_build_reply()`、`discovery_build_ack()`、`discovery_poll()`）
- 改动内容：
  - 新增 `DISC_VERSION_V1=1`、`DISC_VERSION_V2=2`，当前版本改为 v2；固件版本 `0x0101` → `0x0102`。
  - 新增 `discovery_crc16(data,len,crc)`（多项式 0x1021、初值 0xFFFF，支持分段）与 `discovery_calc(ver,head,head_len,payload,plen)`：v2 用 CRC16，v1 沿用累加和；头 26B 与 payload 分段计算，跳过中间 2B 校验字段。
  - `discovery_parse()` 接受 v1/v2，按版本校验，校验通过后把版本存入 `s_req_ver`；`discovery_build_reply()`/`discovery_build_ack()` 用 `s_req_ver` 填版本并计算对应校验，**应答版本跟随请求版本**，v1 旧上位机仍可互通。
  - REPLY/ACK 目标 IP 由 `peer_ip` 改为广播 `s_bcast = {255,255,255,255}`，目标端口仍用 `peer_port`；`peer_ip` 因 ioLibrary `recvfrom()` 要求非空缓冲而保留并加 `(void)` 消除未用警告。
  - `discovery_poll()` 在 LED 快闪前忽略 magic 匹配且类型为 REPLY/ACK 的广播包，避免全广播环境下其它设备的应答误触发 LED 诊断。
- 影响范围：固件发现协议版本升 v2；v1 请求仍被接受并以 v1 应答；REPLY/ACK 变为二层广播，同网段所有主机可见；socket1 资源不变。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 退出码 0；用独立 C 实现对同一测试向量算出 `FW_CRC=DAA4`，与上位机 Python 实现的 `crc=DAA4` 一致；未上板抓包验证广播回包。
- 遗留风险 / 待办：全广播会增加同网段流量；未实现租约续租外的其它协议扩展；未做实板抓取 REPLY/ACK 广播包与 v1 旧上位机互通验证。
- 关联记录：37、38、44

### [44] 上位机协议升级 v2：CRC16、固定端口绑定与随机 session
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户选择「全广播 + CRC16（按上面 4 步改，协议升 v2）」
- 问题现象 / 需求描述：设备改为广播回 REPLY/ACK 后，上位机原绑定随机端口（`bind(ip,0)`）收不到；需同步升级校验算法并避免多实例 session 撞车。
- 根本原因：UDP 广播回包投递到固定端口 50000；原 session 由 `time.time()` 生成，同一秒启动的实例可能相同；累加和检错弱。
- 改动位置：`find_dev/host/device_finder.py`（docstring、imports、版本常量、`_crc16()`/`_calc()`、`build_frame()`、`parse_frame()`、`__init__()`、`_open_socket()`、`_build_ui()`）
- 改动内容：
  - 新增 `import random`、`VERSION_V1=1`、`VERSION=2`；新增 `_crc16(data,crc=0xFFFF)` 与 `_calc(ver,head,payload)`（v2 分段 CRC，v1 累加和）。
  - `build_frame(..., ver=VERSION)` 按版本计算校验；`parse_frame()` 接受 v1/v2 并调用 `_calc(ver,...)` 校验，返回值新增 `version` 字段；发送默认 v2。
  - `_open_socket()` 改为 `setsockopt(SO_REUSEADDR,1)` 后 `bind((self.bind_ip, DEFAULT_PORT))`，以接收设备广播回包。
  - `self.session` 由 `int(time.time()) & 0xFFFFFFFF` 改为 `random.getrandbits(32)`。
  - 工具栏「端口」输入框改为固定文字 `端口：50000（固定）`（端口必须固定才能收到广播回包）；`self.port` 保留供 `discover()` 读取目标端口。
  - 修复自测发现的实际缺陷：`_calc()` 中分段 CRC 参数顺序由 `_crc16(_crc16(head), payload)` 更正为 `_crc16(payload, _crc16(head))`，否则构造 v2 帧会抛 `TypeError`。
- 影响范围：上位机编解码、socket 绑定、session 生成、工具栏 UI；同一 PC 多实例依赖 `SO_REUSEADDR`，session 随机化降低串包概率；旧版固件（v1）仍可解析上位机下发的 v1 帧。
- 验证方式：`python -m py_compile` 退出码 0；自测脚本验证分段 CRC 与独立查表实现一致、v2 帧可解析、v1 帧兼容、篡改 payload 后校验失败，输出 `V2_PROTOCOL_OK crc=DAA4`；临时测试脚本与编译产物已删除。
- 遗留风险 / 待办：固定端口 50000 被其它程序占用时 `bind()` 会抛异常，未做捕获提示；v1 兼容仅在上位机解析侧验证，未与真实旧固件联调；未启动 GUI 验证交互（无显示环境）。
- 关联记录：36、38、42、43

### [45] 固件新增设置设备名称消息（GBK / 限长 32B）
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「可以修改一个设备的信息，可以使用中文的内容，使用GBK的编码，限制整体的字符的长度。」
- 问题现象 / 需求描述：`REPLY` 的 `name[32]` 是编译期常量，上位机只能读不能改；需要支持中文名称并按 GBK 编码、限制长度。
- 根本原因：设备名称无写入路径且为 `const`，协议中没有对应命令。
- 改动位置：`Core/Src/discovery.c`（文件头协议注释、消息类型宏、`DISC_NAME_MAX`、静态名称缓冲、`discovery_parse()`、`discovery_apply_name()`、`discovery_poll()`、固件版本）
- 改动内容：
  - 新增 `MSG_SET_NAME=5u` 与 `DISC_NAME_MAX=32u`；`s_dev_name` 由 `const uint8_t[32]` 改为可写缓冲，初值保持 `STM32F103-W5500-WebFont`。
  - `discovery_parse()` 接受 `MSG_SET_NAME`，要求 payload 长度 1..32B，`target` 与 `MSG_SET` 一样必须精确匹配本机 MAC；校验沿用 v1 累加和 / v2 CRC16 的版本协商。
  - 新增 `discovery_apply_name(name,len)`：先清零 32B 再拷贝，不足补 0；`discovery_poll()` 增加处理分支，广播回 ACK 后应用，ACK 仍跟随请求版本。
  - `REPLY` 的 `name[32]` 直接回报当前缓冲内容，上位机按 GBK 解码即可显示中文。
  - 固件版本 `0x0102` → `0x0103`（协议版本仍为 v2）。
- 影响范围：固件发现协议新增消息类型；名称仅在 RAM 生效，掉电恢复默认名；不改变 IP/掩码/DHCP 配置逻辑与 REPLY 长度（仍 51B）。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 退出码 0；名称未做实板写入与掉电恢复验证。
- 遗留风险 / 待办：名称未持久化到 Flash，掉电丢失；固件不会校验 GBK 字节序列是否合法（仅按长度收），非法编码由上位机写入侧拒绝；未做实板联调。
- 关联记录：38、43、46

### [46] 上位机增加设备名称编辑与 GBK 限长
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「可以修改一个设备的信息，可以使用中文的内容，使用GBK的编码，限制整体的字符的长度。」
- 问题现象 / 需求描述：右侧详情只能显示设备名，无法修改；需要支持中文并按 GBK 编码、限制整体字节长度。
- 根本原因：UI 无名称输入框，协议解析无 `MSG_SET_NAME`，`decode_text()` 优先 UTF-8 不适合 GBK 设备名。
- 改动位置：`find_dev/host/device_finder.py`（docstring、常量、`decode_text()`、`_build_ui()`、`_limit_name()`、`set_device_name()`、`_show_detail()`、`set_device_ip()`、`_on_ack()`）
- 改动内容：
  - 新增 `MSG_SET_NAME=5`、`NAME_MAX=32`；docstring 补充 SET_NAME 帧格式。
  - `decode_text()` 解码顺序由 `('utf-8','gbk')` 改为 `('gbk','utf-8')`，使固件下发的 GBK 中文正确显示；ASCII 默认名仍正常。
  - 「参数配置」区新增「设备名称」输入框、「写入名称」按钮与提示 `GBK 编码，≤32 字节（约 16 汉字）`；「其他配置（预留）」区保持空白不变。
  - 新增 `_limit_name()`：通过 `StringVar.trace_add('write')` 按 GBK 字节数实时截断到 32B，截断在双字节中间时用 `decode('gbk','ignore')` 丢弃残字节；`status` 未创建时用 `getattr` 保护。
  - 新增 `set_device_name()`：严格 `encode('gbk')`（非法字符提示）、校验 1..32B、广播下发 `MSG_SET_NAME` 帧、记录 `pending_params=('name',text)`。
  - `pending_params` 改为带标签元组：`('net',ip,sn,gw,is_dhcp)` 与 `('name',text)`，`_on_ack()` 按标签分别更新网络参数或名称；`_show_detail(sync_inputs=True)` 同步名称输入框。
- 影响范围：上位机 UI、名称编解码与 ACK 处理；网络参数写入路径因 `pending_params` 加标签而同步调整；协议与 v2 CRC16 不变。
- 验证方式：`python -m py_compile` 退出码 0；自测脚本验证中文/中英混合/16 汉字边界的 GBK 帧往返、32B 补零解码、ASCII 默认名解码、17 汉字超限判定，输出 `NAME_GBK_OK max=32B`；临时脚本已删除。
- 遗留风险 / 待办：名称仅存在于固件 RAM，掉电恢复默认名；未启动 GUI 验证输入实时截断交互（无显示环境）；未做实板写入验证。
- 关联记录：39、43、45

### [47] 删除上位机重复的设备详情区
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：用户需求「其实不用单独显示一遍设备的详情内容，，因为参数里面的内容就是显示的设备内容。」
- 问题现象 / 需求描述：右侧「设备详情」区与「参数配置」区重复显示 IP/掩码/网关/IP 模式/名称，界面冗余；MAC、端口、工作模式、固件、状态、最后响应在左侧列表已有列，无需再显示一遍。
- 根本原因：早期为展示设备全量信息单独建了只读区，后续参数配置区补齐了同名字段，形成重复。
- 改动位置：`find_dev/host/device_finder.py`（`__init__()`、`_build_ui()`、`_show_detail()`、`_on_reply()`）
- 改动内容：
  - `__init__()` 删除 `self.detail_vars = {}`。
  - `_build_ui()` 删除整个「设备详情」LabelFrame 及 11 个只读字段（名称/MAC/IP/掩码/网关/模式/端口/固件/状态/最后响应），配置区改为唯一显示入口并更新注释。
  - `_show_detail()` 去掉 `sync_inputs` 参数：选中设备时把 `ip/sn/gw/dhcp/name` 填入配置输入框；未选中或清空时把这些输入项置空、模式复位为「静态」。
  - `_on_reply()` 删除 `if mac == self.selected_mac: self._show_detail(mac, sync_inputs=False)`，自动发现不再刷新只读区（该区已删除），也避免覆盖用户正在编辑的输入。
  - `_on_ack()`、`_render()`、`_on_select()` 的 `_show_detail()` 调用保持不变（参数已兼容）。
- 影响范围：仅上位机右侧 UI 布局与选中回填逻辑；左侧列表列、设备发现/配置/名称写入协议均不变；`MAC/端口/模式/固件/状态/最后响应` 仍可从左侧列表查看。
- 验证方式：`python -m py_compile` 退出码 0；全文搜索 `detail_vars`、`sync_inputs` 均为 0 处残留；未启动 GUI 验证布局（无显示环境）。
- 遗留风险 / 待办：选中设备后自动发现刷新设备 IP 时，配置输入框不会跟着更新（需重新点选设备），这是为避免覆盖用户编辑而有意为之；未做 GUI 实机验证。
- 关联记录：34、39、46

### [48] 归档 find_dev 开发进度（记录 29-47）
- 时间：2026-11-24（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户需求「现在的进度可以进行一次归档了。」
- 问题现象 / 需求描述：记录 29-47 的固件与上位机改动尚未纳入版本控制；工作区有 5 个已跟踪文件修改、4 个新增源码文件与 `host/` 目录未跟踪，需按记录 28 的方式做一次 Git 备份归档。
- 根本原因：上次归档停留在提交 `860123e`（记录 28），此后 19 条工作记录对应的代码变更未提交。
- 改动位置：`Core/WORKLOG.md`（新增记录 48）、Git 暂存区与提交历史
- 改动内容：
  - 归档前确认 `host/` 目录仅含 `device_finder.py`，无 `__pycache__` 等临时产物；暂存区为空。
  - 本次纳入归档的已跟踪修改：`Core/Src/http_server.c`、`Core/Src/main.c`、`Core/WORKLOG.md`、`MDK-ARM/NET_test.uvprojx`。
  - 本次纳入归档的新增文件：`Core/Inc/discovery.h`、`Core/Inc/netcfg.h`、`Core/Src/discovery.c`、`Core/Src/netcfg.c`、`host/device_finder.py`。
  - 覆盖功能：UDP 发现与广播应答、LED 三态诊断、网卡选择与有限广播、网络参数配置与 DHCP 客户端、设备列表常驻、协议 v2（CRC16 + 全广播）、GBK 中文设备名、移除重复详情区。
- 影响范围：仅版本控制历史；不改变任何源码行为；`.gitignore` 已排除 Keil 编译产物与调试器本地配置。
- 验证方式：归档后执行 `git status --short` 确认工作区干净、`git log -1` 确认提交号；推送状态见「遗留风险」。
- 遗留风险 / 待办：本地提交与远端推送是否同时完成，以本轮实际执行结果为准；未做归档后重新编译验证（无 Keil 环境）。
- 关联记录：28、47

### [49] 固件新增 SET_ALL 合并配置消息
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求「现在把python上位机的修改设置的配置改成一个保存配置的选项。」
- 问题现象 / 需求描述：上位机原有「写入配置」与「写入名称」两个按钮，分两帧下发、两次 ACK；用户希望合并为一个「保存配置」选项。
- 根本原因：协议缺少一次写入全部参数的消息类型，只能分两条命令完成。
- 改动位置：`Core/Src/discovery.c`（文件头协议注释、消息类型/长度宏、固件版本、`discovery_parse()`、`discovery_apply_all()`、`discovery_poll()`）
- 改动内容：
  - 新增 `MSG_SET_ALL=6u`，payload 格式 `dhcp[1] ip[4] sn[4] gw[4] name[1..32]`，长度范围 `DISC_SET_ALL_MIN=14` 至 `DISC_SET_ALL_MAX=45`。
  - `discovery_parse()` 接受新类型、校验长度范围，`target` 与 SET/SET_NAME 一样必须精确匹配本机 MAC。
  - 新增 `discovery_apply_all()`：解析模式/IP/掩码/网关交给 `netcfg_apply()`，余下字节交给 `discovery_apply_name()`，一次完成全部配置。
  - `discovery_poll()` 增加分支：广播回一个 ACK 后调用 `discovery_apply_all()` 并触发 LED 常亮；原 SET/SET_NAME/旧格式仍保留兼容。
  - 固件版本 `0x0103` → `0x0104`（协议版本仍为 v2）。
- 影响范围：固件发现协议新增消息类型；名称仍只在 RAM；REPLY 长度与 v2 CRC16 校验不变；旧上位机的 SET/SET_NAME 命令仍可用。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 退出码 0；未做实板联调。
- 遗留风险 / 待办：未实板验证单帧写入与 ACK；名称未持久化。
- 关联记录：45、46、50

### [50] 上位机合并为单一「保存配置」按钮
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：用户需求「现在把python上位机的修改设置的配置改成一个保存配置的选项。」
- 问题现象 / 需求描述：参数配置区有两个按钮「写入配置」「写入名称」，需要点两次、等两次 ACK，操作分散。
- 根本原因：旧协议把网络参数与设备名分成两条命令，UI 也随之拆成两个按钮。
- 改动位置：`find_dev/host/device_finder.py`（docstring、消息常量、`_build_ui()`、`save_config()`、`_on_ack()`）
- 改动内容：
  - 新增 `MSG_SET_ALL=6` 与协议说明；删除已无引用的 `MSG_SET`、`MSG_SET_NAME` 常量（固件仍兼容旧格式，docstring 保留说明）。
  - `_build_ui()`：删除「写入配置」「写入名称」两个按钮，合并为一个「保存配置」按钮；名称输入框上移到第 5 行，提示保留。
  - 删除 `set_device_ip()` 与 `set_device_name()`，新增 `save_config()`：一次解析 IP/掩码/网关与 GBK 名称，校验后组装 `dhcp+ip+sn+gw+name` 单帧广播，记录 `pending_params=('all', ip, sn, gw, is_dhcp, name_text)`。
  - `_limit_name()` 保持不变，继续按 GBK 字节实时截断到 32B。
  - `_on_ack()` 简化为单一 `all` 分支：ACK 成功后一次性更新名称/IP/掩码/网关/IP 模式/状态并回填输入框。
- 影响范围：上位机 UI 与写入流程；只发 SET_ALL 一帧、只等一个 ACK；自动发现、网卡选择、列表常驻、v2 CRC16 均不变。
- 验证方式：`python -m py_compile` 退出码 0；自测验证中文/16 汉字/ASCII 名称的 SET_ALL 帧往返与 14..45B 边界、旧方法已删除、新方法存在，输出 `SETALL_OK min=14B max=45B`；临时脚本已清理。
- 遗留风险 / 待办：未启动 GUI 验证交互（无显示环境）；未做实板联调；固件与上位机需同步更新。
- 关联记录：45、46、49

### [51] 新增设备配置持久化模块 devcfg（Flash 最后一页 + UID 派生唯一 MAC）
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户需求原文「现在把保存的信息，保存到单片机的flash中的最后一个扇区，我使用的是103C8。单片机上电的时候检查flash有没有被写入内容，没有被写入内容就直接使用默认的配置，现在的程序里面没有对于查找来说是不是没有办法查找多个设备的信息，并且我发现怎么w5500的mac地址怎么都是一样的。」
- 问题现象 / 需求描述：原 IP/掩码/网关/DHCP/设备名仅存 RAM，掉电丢失；所有 W5500 使用编译期固定 MAC `02:08:DC:11:22:38`，上位机 `self.devices` 以 `src` MAC 为字典 key，多设备互相覆盖，广播下发配置时所有设备 target 均匹配导致误配置。
- 根本原因：无 Flash 持久化模块；MAC 为编译期常量，不随芯片变化，无法区分多台设备。
- 改动位置：`Core/Inc/devcfg.h`（新建）、`Core/Src/devcfg.c`（新建）、`Core/Src/main.c`、`Core/Src/w5500_port.c`、`Core/Src/netcfg.c`、`Core/Src/discovery.c`
- 改动内容：
  - 新建 `devcfg_t`（magic/version/mode/ip/sn/gw/dns/mac/name/crc）及 `devcfg_init/get/save/set_net/set_name`；`devcfg_init()` 读 `0x0800FC00`（C8 最后一页，1KB），magic+CRC 有效则加载，否则用默认配置。
  - 默认 MAC 前 3 字节 `02:08:DC`（本地管理单播 OUI），后 3 字节取 UID（`0x1FFFF7E8` 第 3 个字）低 24 位，保证每片唯一。
  - `main.c` 在 `w5500_port_init()` 前调用 `devcfg_init()`；`w5500_port.c` 由 `devcfg_get()` 取 MAC/IP/SN/GW/DNS/mode 写 W5500；`netcfg_init()` 从 devcfg 取网络参数；`discovery_init()` 从 devcfg 取 MAC 与名称。
- 影响范围：启动流程、W5500 初始化、网络参数来源、发现协议的 `src`/`target` MAC；占用 Flash 最后一页存放配置。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 5 个 C 文件通过（仅 CMSIS 既有指针警告）；UID 派生逻辑人工核对；未上板验证 Flash 擦写与多设备识别。
- 遗留风险 / 待办：若固件超过 63KB 会与最后一页冲突，需在 Keil 构建后确认映射大小；未上板验证擦写寿命与多设备列表区分。
- 关联记录：52、53、54

### [52] 修复 devcfg CRC 覆盖范围缺陷
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：缺陷修复
- 触发来源：记录 51 实现后的自检发现
- 问题现象 / 需求描述：原按 `(uint16_t)(sizeof(devcfg_t) - 2u)` 计算 CRC。实测 `sizeof(devcfg_t)=64`、`offsetof(devcfg_t, crc)=60`、`crc` 字段在偏移 60..61、末尾 2 字节补齐；范围 62 会把 `crc` 字段本身计入。写入时 `crc` 尚未赋值（按 0 计算），读取时 `crc` 为已存值，两者必然不等，校验永远失败、每次上电退回默认配置，Flash 持久化形同虚设。
- 根本原因：用 `sizeof - 2` 推断 CRC 覆盖范围，未考虑结构体对齐补齐与 `crc` 字段本身参与计算。
- 改动位置：`Core/Src/devcfg.c`（宏定义区、`devcfg_init()`、`devcfg_save()`）
- 改动内容：
  - 修改前：`devcfg_crc16((const uint8_t *)flash, (uint16_t)(sizeof(devcfg_t) - 2u))`（写入侧同）。
  - 修改后：新增 `#include <stddef.h>` 与 `#define DEVCFG_CRC_LEN offsetof(devcfg_t, crc)`；两处 CRC 计算长度统一改为 `(uint16_t)DEVCFG_CRC_LEN`（=60）。
- 影响范围：仅 Flash 读写校验逻辑；不改变 Flash 布局与结构定义；旧设备最后一页 magic/CRC 均为 0xFF，无兼容问题。
- 验证方式：临时 C 程序实测 `sizeof=64 offsetof_crc=60 write_words=32`，写入 CRC=`1A80`、读取 CRC=`1A80` 一致，并确认旧范围 62 确实包含 `crc` 字段；`gcc -fsyntax-only` 通过；临时文件已删除。
- 遗留风险 / 待办：无
- 关联记录：51

### [53] 配置下发成功后写入 Flash 并同步持久化缓存
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：同记录 51（「保存的信息」须真正落盘）
- 问题现象 / 需求描述：仅有 devcfg 模块不足以持久化——若 `netcfg_apply()`/`discovery_apply_name()` 不回写缓存，或 `discovery_poll()` 应用配置后不调用 `devcfg_save()`，Flash 中仍是旧值，掉电后配置无法恢复；DHCP 报文仍用编译期固定 MAC，多设备 DHCP 客户端 ID 相同。
- 根本原因：持久化模块与运行时配置路径未接线。
- 改动位置：`Core/Src/netcfg.c`（`s_mac`、`netcfg_init()`、`netcfg_apply()`）、`Core/Src/discovery.c`（文件头注释、版本宏、`discovery_apply_name()`、`discovery_poll()` 三分支）
- 改动内容：
  - `netcfg_apply()` 参数校验后调用 `devcfg_set_net(mode, ip, sn, gw)`；`netcfg_init()` 从 devcfg 载入 `s_mac`（原为 `const NET_MAC_ADDR`）供 DHCP 报文 CHADDR/client ID 使用。
  - `discovery_apply_name()` 调用 `devcfg_set_name()`；`MSG_SET`/`MSG_SET_NAME`/`MSG_SET_ALL` 三分支 apply 成功后各加 `(void)devcfg_save()`。
  - 固件版本 `0x0104` → `0x0105`；文件头补充持久化与 UID MAC 说明。
- 影响范围：三种配置下发各增加一次整页擦写（数十 ms 阻塞）；DHCP 报文 MAC 改为唯一值；REPLY 回报的固件版本变化。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 5 个 C 文件通过（仅 CMSIS 既有指针警告）；未上板验证擦写时序与 DHCP 交互。
- 遗留风险 / 待办：Flash 擦写期间关中断、阻塞主循环，配置下发瞬间可能丢包；未验证频繁下发的 Flash 寿命；未做实板联调。
- 关联记录：51、52、54

### [54] Keil 工程加入 devcfg.c 并显式包含 flash_ex 头文件
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：新增 `devcfg.c` 需参与编译
- 问题现象 / 需求描述：`devcfg.c` 未列入 `.uvprojx` 不会被编译，`devcfg_*` 符号链接失败；`stm32f1xx_hal_conf.h` 仅包含 `stm32f1xx_hal_flash.h`，未包含 `_ex`，`HAL_FLASHEx_Erase`/`FLASH_EraseInitTypeDef` 不可见。
- 根本原因：Keil 工程需显式列出源文件；HAL 配置文件未按模块自动包含 `stm32f1xx_hal_flash_ex.h`。
- 改动位置：`MDK-ARM/NET_test.uvprojx`（`Application/User/Core` 分组）、`Core/Src/devcfg.c`（头文件包含区）
- 改动内容：
  - `NET_test.uvprojx` 在 `discovery.c` 条目后新增 `devcfg.c`（`../Core/Src/devcfg.c`）。
  - `devcfg.c` 增加 `#include "stm32f1xx_hal_flash_ex.h"`；`stm32f1xx_hal_flash_ex.c` 原已在 Drivers 分组中，无需新增。
- 影响范围：Keil 编译输入；不改变运行逻辑。
- 验证方式：`gcc -fsyntax-only` 通过（`_ex` 头可见）；未在 Keil 中实际构建（本机无 Keil 环境）。
- 遗留风险 / 待办：未做 Keil 全量编译与烧录验证。
- 关联记录：51、52

### [55] 交换 socket 分配并新增统一分配头文件
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：用户原文「我需要把这个网络发现的功能移动到第一个socket中，将网页的功能移动到第二个功能中」「在工程的移植方面也要简单和可靠」
- 问题现象 / 需求描述：原 HTTP= socket0、发现= socket1、DHCP= socket2，编号硬编码在三个模块中；用户要求发现改到 socket0、网页改到 socket1，并让移植时可一处调整。
- 根本原因：socket 编号以字面量散落在 `discovery.c`/`http_server.c`/`netcfg.c`，调整需改多处且易漏。
- 改动位置：`Core/Inc/net_socket.h`（新建）、`Core/Src/discovery.c`、`Core/Src/http_server.c`、`Core/Src/netcfg.c`、`Core/Inc/discovery.h`
- 改动内容：
  - 新建 `net_socket.h`：`NET_SOCK_DISCOVERY=0`、`NET_SOCK_HTTP=1`、`NET_SOCK_DHCP=2`，注明 socket3~7 预留。
  - 三模块分别由 `DISCOVERY_SOCKET`/`HTTP_SOCKET`/`DHCP_SOCKET` 宏引用统一定义，不再写字面量；DHCP 仍为 2，无冲突。
  - `discovery.h`/`discovery.c` 文件头注释由 socket1 改为 socket0。
- 影响范围：三个网络模块的 socket 绑定；HTTP 与发现的逻辑不变；`net_socket.h` 位于 `Core/Inc`（已在 Keil IncludePath），无需改 `.uvprojx`。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 6 个 C 文件退出码 0；全文搜索确认无遗留字面量 socket 定义；未上板。
- 遗留风险 / 待办：Keil 全量构建与实机 socket 绑定未验证。
- 关联记录：56、57

### [56] 重构发现模块结构：分层 + 消息注册表 + 统一回复
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：用户原文「检查第一个功能，要优化一下结构，这个功能做好协议的完整和扩展，后续可能需要补充其他的功能，尤其参数方面的问题，还有回复机制的问题」
- 问题现象 / 需求描述：`discovery.c` 为单文件过程式代码：消息类型判断散落在 `discovery_parse` 与 `discovery_poll` 两处；REPLY/ACK 各自重复拼 26B 帧头与校验；SET/SET_ALL 各自解析载荷；新增消息需同时改解析与轮询，扩展困难。
- 根本原因：缺少分层与统一扩展点，帧构造/参数解析/回复发送逻辑分散。
- 改动位置：`Core/Src/discovery.c`（整体重写，协议行为严格保持）、`Core/Inc/discovery.h`（接口文档更新）
- 改动内容：
  - 新增 `discovery_request_t` 结构，解析结果以结构传递，处理函数不再依赖缓冲区偏移。
  - [参数层] 新增 `discovery_params_t` 与 `discovery_params_parse_net/parse_all/apply`，SET/SET_ALL 载荷统一解析为结构、统一应用并一次落盘。
  - [帧层] 新增 `discovery_frame_init/finalize/send`，REPLY/ACK 共用帧头构造、校验填充与广播发送，消除重复。
  - [处理层] `discovery_on_discover/set/set_name/set_all` 四个处理函数；ACK 构造收敛到 `discovery_send_ack`，保持「先 ACK 后应用」语义。
  - [注册表] 新增 `s_msg_table`（类型/长度范围/目标匹配规则/处理函数），`discovery_parse` 按表校验长度与目标、`discovery_poll` 按表分派；新增消息只需加一行。
  - 固件版本 `0x0105` → `0x0106`。
- 影响范围：仅发现模块内部组织；对外接口 `discovery_init/poll` 不变；协议帧格式、v1/v2 校验、广播回复、Flash 持久化行为与重构前一致。
- 验证方式：`gcc -fsyntax-only` 退出码 0；协议回归自测：复现新帧构造后由上位机 `parse_frame()` 解析，REPLY(79B)/ACK v2(29B)/ACK v1(29B)/SET_ALL(45B) 全部通过，篡改校验被拒绝，输出 `RESULT OK`；未上板。
- 遗留风险 / 待办：未做 Keil 全量编译与实板联调；新增消息时仍需同步上位机协议常量。
- 关联记录：55、57

### [57] 提升发现模块可移植性：LED 可裁剪与遗留宏清理
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：重构优化
- 触发来源：同记录 55（「工程移植方面也要简单和可靠」）
- 问题现象 / 需求描述：发现模块的 LED 诊断直接绑定 `LED_GPIO_Port/LED_Pin`，移植到无该 LED 的工程需删代码；`w5500_port.h` 残留已无引用的 `NET_MAC_ADDR`（编译期固定 MAC），易被误用导致多设备 MAC 相同。
- 根本原因：诊断功能与协议逻辑耦合、引脚硬编码；历史遗留宏未随 UID MAC 方案清理。
- 改动位置：`Core/Src/discovery.c`（诊断层）、`Core/Inc/w5500_port.h`
- 改动内容：
  - 新增 `DISCOVERY_LED_ENABLE` 编译开关（默认 1）；设为 0 时整个 LED 状态机不参与编译，引脚宏 `DISCOVERY_LED_PORT/PIN` 可覆盖，不改动协议处理代码。
  - 删除 `w5500_port.h` 中无引用的 `NET_MAC_ADDR`，并把默认参数注释改为「仅在 devcfg 校验失败时使用，MAC 由 UID 派生」。
- 影响范围：发现模块 LED 行为默认不变（开关=1）；其它模块无感知；`NET_MAC_ADDR` 已全库确认无引用后才删除。
- 验证方式：全文搜索 `NET_MAC_ADDR` 0 处残留；`gcc -fsyntax-only` 退出码 0（默认开关）。
- 遗留风险 / 待办：`DISCOVERY_LED_ENABLE=0` 分支未单独做语法验证；未上板。
- 关联记录：55、56

### [58] 归档当前进度到 Git，并补充 Python 缓存忽略规则
- 时间：2026-11-25（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户「将当前的进度提交一次。」
- 问题现象 / 需求描述：记录 49–57 的固件与上位机改动自提交 `74136a1`（记录 48 归档）后一直未纳入版本控制；工作区有 10 个已跟踪文件修改、3 个新增源文件（`devcfg.h`/`net_socket.h`/`devcfg.c`）及未跟踪的 `host/__pycache__/` 编译缓存。
- 根本原因：上次归档停留在 `74136a1`，此后 Flash 持久化、协议 v2、GBK 名称、SET_ALL、socket 交换与发现模块重构等改动未提交；`.gitignore` 缺少 Python 缓存规则（记录 29 遗留）。
- 改动位置：`.gitignore`（根目录）、`Core/WORKLOG.md`（本条记录及两张汇总表）；Git 暂存区与提交历史
- 改动内容：
  - `.gitignore` 新增 `__pycache__/` 与 `*.pyc` 忽略规则，避免 `find_dev/host/__pycache__/device_finder.cpython-311.pyc` 入库（记录 29 遗留待办）。
  - `git add -A` 纳入记录 49–57 全部改动；核对暂存区不含 Python 缓存文件。
  - 执行 `git commit` 生成本地提交（提交号以实际执行结果为准，不在日志中预先写死）。
- 影响范围：仅 Git 历史、远端与 `.gitignore` 规则；不改变任何源码行为；Python 缓存文件不再被版本控制跟踪。
- 验证方式：提交后执行 `git status --short` 确认工作区干净、`git log -1` 确认提交号、`git rev-parse HEAD` 与 `origin/master` 对比确认同步状态。
- 遗留风险 / 待办：是否推送远端以本轮实际执行结果为准；未做归档后 Keil 全量编译验证（本机无 Keil 环境）；物理删除 `host/__pycache__/` 因工具边界（工作区为 `Core` 目录）未执行，但已被忽略规则排除，不影响提交。
- 关联记录：48、57

### [59] 新增第四层网络通道管理设计文档（草案）
- 时间：2026-12-03（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户「你帮我第四层的设计概念整理成文字，设计文件」；前面多轮关于第四层封装的问答（缓冲区式 API、socket 复用、冗余机制、临界区）
- 问题现象 / 需求描述：第四层封装的架构、API、socket 规划、复用与冗余机制散落在多轮对话中，缺少一份可追溯的设计文件；用户需要文档化的设计概念以便后续编码落地。
- 根本原因：此前第四层设计仅以口头问答形式讨论，未形成文档；编码前需要一份统一的设计依据。
- 改动位置：`Core/docs/net_channel_design.md`（新建）
- 改动内容：新建设计文档，包含 10 个章节：① 背景与目标；② socket 资源规划（sock0 发现独占 / sock1 复用 / sock2~6 业务 / sock7 冗余，5+1 与 6+0 两种取舍）；③ 配置数据结构与 Flash 存储（复用 devcfg 最后一页）；④ 缓冲区式通道 API（直接用 W5500 硬件缓冲、只维护状态，含 RX RECV 命令与 TX SEND 命令约束）；⑤ 复用通道三态切换（DHCP→HTTP→升级）；⑥ 冗余切换机制（单向轮换，检测/切换/清状态）；⑦ 与现有模块的关系；⑧ 六步实施路径；⑨ 待确认事项；⑩ 总结。
- 影响范围：仅新增设计文档，不改动任何源码、配置或协议；不影响现有构建与运行行为。
- 验证方式：文档内容人工核对，与多轮问答结论逐项比对一致；无编译验证需求（纯文档）。
- 遗留风险 / 待办：文档中列出 5 项待确认事项（业务通道默认数量、misc 内容、配置通道协议、缓冲大小、冗余修复策略）；设计尚未编码实现。
- 关联记录：55、56、57、58

### [60] 备份第四层设计草案与 Keil 工程状态到 Git
- 时间：2026-12-04（本轮对话，精确时分未记录，待确认）
- 类型：配置调整
- 触发来源：用户「现在备份现有的版本，然后开始实现第四层的代码框架」
- 问题现象 / 需求描述：记录 59 的设计文档与 Keil 工程状态（编译器版本记录、界面布局）尚未纳入版本控制，实施第四层编码前需要先备份，便于回退。
- 根本原因：上次提交 `4b3def5` 之后新增了设计文档与 Keil 保存改动。
- 改动位置：Git 提交历史；涉及 `Core/WORKLOG.md`、`Core/docs/net_channel_design.md`、`MDK-ARM/NET_test.uvprojx`、`NET_test.uvoptx`、`NET_test.uvguix.HiBO`
- 改动内容：`git add -A` 后 `git commit`，生成提交 `6b8e42f`（5 文件，479 增 / 94 删）；提交前核对 Keil 改动均为 IDE 正常保存，无意外变更。
- 影响范围：仅 Git 历史；不改变源码行为。
- 验证方式：`git log -1` 确认提交号 `6b8e42f`；`git status --short` 为空。
- 遗留风险 / 待办：未推送远端。
- 关联记录：59

### [61] 实现第四层网络通道管理代码框架（netch）
- 时间：2026-12-04（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户「开始实现第四层的代码框架，注意代码的优化，结构框架更加的简洁」；设计依据 `Core/docs/net_channel_design.md`
- 问题现象 / 需求描述：第四层此前只有设计文档，无代码；需要一个结构简洁、接口清晰的框架，支撑缓冲区式 I/O、socket 复用与冗余切换，且暂不改动现有业务模块。
- 根本原因：设计尚未落地为代码；业务模块仍直接调用 ioLibrary 的 socket API。
- 改动位置：`Core/Inc/netch.h`（新建，106 行）、`Core/Src/netch.c`（新建，354 行）、`MDK-ARM/NET_test.uvprojx`（加入 netch.c 编译条目）
- 改动内容：
  - `netch.h`：定义 8 个逻辑通道 ID、6 种服务类型、`netch_cfg_t`（proto/port/remote）、`netch_stat_t`（状态快照）及三组 API——生命周期（init/poll/open/close/switch/failover）、缓冲区 I/O（rx_ready/rx_count/rx_getc/rx_read；tx_free/tx_write/tx_flush/tx_done）、状态查询（stat）。
  - `netch.c`：状态表 `s_ch[]` + 默认 socket 映射 `s_sock_map[]`；缓冲区式 I/O 直接使用 W5500 硬件缓冲（`wiz_recv_data`/`wiz_send_data`），只维护 `rx_remain`/`tx_pending`/`tx_sending`；读整包后才发 `Sn_CR_RECV`、发送必须 `Sn_CR_SEND`；冗余单向轮换（故障通道换到 sock7，原 socket 成为新冗余）；故障检测基于发送超时（5s）与 socket 状态异常。
  - 自检中发现并修正：`netch_stat()` 初版用结构体强制转换返回快照（字段布局不同会返回错误数据），改为逐字段显式填充。
  - `NET_test.uvprojx` 在 `devcfg.c` 后新增 `netch.c` 条目（`../Core/Src/netch.c`）。
- 影响范围：新增独立模块，不影响现有 discovery/http/netcfg/devcfg 行为（它们尚未接入 netch）；占用 Keil 编译输入一个新源文件。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 netch.c 及 5 个相关文件全部退出码 0；`read_lints` 无诊断；Keil 工程条目核对存在；未上板、未做 Keil 全量构建。
- 遗留风险 / 待办：框架尚未接入业务模块（discovery/http/DHCP 仍用原 socket 调用）；配置持久化（通道表 + misc 存 Flash）与上位机配置命令未实现；`NETCH_TX_TIMEOUT_MS=5000` 为经验值待实机调校；UDP 多包场景下 `rx_remain` 按单块处理，需按实际协议细化。
- 关联记录：59、60

### [62] 新增两个通道的双向 UDP 透传
- 时间：2026-12-08（本轮对话，精确时分未记录，待确认）
- 类型：功能新增
- 触发来源：用户「现在做两个通道，将两个通道做成透传，就是一个通道的收接另一个通道的发，一个通道的发接另一个通道的收」
- 问题现象 / 需求描述：第四层框架（记录 61）只有通道 I/O，没有把两个通道的数据交叉转发的能力；用户需要一条通道的接收数据从另一条通道发出、反之亦然，实现双向透明转发。
- 根本原因：netch 缺少透传对管理与交叉转发路径；且原接收逻辑未处理 UDP 8B 伪头，直接透传会把伪头当数据发出。
- 改动位置：`Core/Inc/netch.h`、`Core/Src/netch.c`、`Core/Src/main.c`
- 改动内容：
  - `netch.h`：状态快照增加 `peer_ip[4]`/`peer_port`；新增 `netch_tx_set_peer()`、`netch_bridge_start()`、`netch_bridge_poll()`；集中定义透传通道与端口（`NETCH_BRIDGE_A=BIZ1/sock3` 50010、`NETCH_BRIDGE_B=BIZ2/sock4` 50011）。
  - `netch.c`：
    - 修正 UDP 接收：`netch_rx_ready()` 在 UDP 且 RSR≥8 时先读 8B 伪头，解析对端 IP/端口与真实数据长度存入通道状态，`rx_remain` 只计纯数据（避免伪头被当数据转发出去）；TCP 仍按 RSR 直读。
    - `open_socket()`：UDP 配置了 `remote_ip` 时预设 `Sn_DIPR/DPORT`。
    - 新增 `netch_tx_set_peer()`：运行时写 `Sn_DIPR/DPORT`，供透传把源对端设为目标通道发送目标。
    - 新增 `netch_bridge_start/poll` 与 `bridge_forward()`：每周期每方向最多搬 `NETCH_BRIDGE_CHUNK=256B`，目标通道 `tx_sending` 时先推进 `SENDOK`，未发完则本周期跳过；转发前把源通道 peer 设为目标通道发送目标。
  - `main.c`：引入 `netch.h`/`socket.h`；初始化 `netch`、以 UDP 打开 BIZ1(50010)/BIZ2(50011)、`netch_bridge_start()`；主循环增加 `netch_poll()` + `netch_bridge_poll()`。
- 影响范围：新增 sock3/sock4 两个 UDP 通道（与发现 0/HTTP 1/DHCP 2 无冲突）；现有三个模块行为不变；MCU 增加 256B 中转缓冲（W5500 两 socket 间无法直接搬运，物理必需）。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 `netch.c`/`main.c` 退出码 0；`read_lints` 无诊断；核对透传函数与 main 接线齐全；未上板联调。
- 遗留风险 / 待办：UDP 大数据包（>256B）按周期分块转发，包边界与顺序需实机验证；两通道对端地址采用"源地址回传"策略，需确认符合实际拓扑；`netch_poll` 的故障检测与透传通道的交互未做实机验证；端口 50010/50011 为默认值待确认。
- 关联记录：61

### [63] 上位机新增通道配置文件与配置界面（补记）
- 时间：2026-12-08 15:19（补记于本轮；界面与配置文件实现于上一轮对话，当时漏写日志）
- 类型：功能新增
- 触发来源：用户「上位机增加配置文件」→ 澄清「我说的配置文件，指的就是通道的配置模式，是TCP还是UDP，端口号，使能还是禁用，还有通道的选择」「是之前预留的配置选项」
- 问题现象 / 需求描述：上位机原「其他配置（预留）」区域为空，第四层 NetCh 通道只在下位机框架中定义，上位机无法设置/保存通道选择、TCP/UDP 模式、端口、使能。预期：在预留区域提供 8 通道表格与编辑区，并持久化到本地 JSON 配置文件。
- 根本原因：上位机此前未实现通道配置的本地存储与界面入口；经确认协议未扩展，本轮只需本地配置，不新增下发报文。
- 改动位置：`host/device_finder.py`、`host/channels.json`
- 改动内容：
  - `device_finder.py`：
    - 新增 `import json`、`import os`、`from tkinter import messagebox`。
    - 新增常量 `CHANNEL_FILE`（脚本同目录 channels.json）、`CHANNEL_NAMES`（DISCOVER/SERVICE/BIZ0..BIZ4/SPARE）、`PROTO_TEXT`（UDP/TCP）。
    - 新增 `load_channels()`：构造 8 条默认配置（0 DISCOVER UDP 50000 使能、1 SERVICE TCP 80 使能、3 BIZ1 UDP 50010 使能、4 BIZ2 UDP 50011 使能，其余禁用），再用 JSON 覆盖合法字段（proto∈UDP/TCP、port∈0..65535），文件缺失或格式错误时回退默认值。
    - 新增 `save_channels(channels)`：写 JSON 到 `CHANNEL_FILE`，返回 `(bool, 消息)`。
    - `__init__()` 增加 `self.channels = load_channels()`。
    - `_build_ui()` 将「其他配置（预留）」替换为「通道配置（NetCh）」：Treeview 列 ID/通道/模式/端口/使能 + 模式 Combobox + 端口 Entry + 使能 Checkbutton + 应用按钮 + 保存通道配置到文件按钮。
    - 新增 `_render_channels()`、`_on_channel_select()`、`_apply_channel()`（校验端口 0..65535）、`_save_channel_file()`；应用后状态栏提示「仅本地，未下发设备」。
  - `channels.json`：新建，version=1，channels 含 8 条 id 0..7 的配置，默认端口与固件 `netch.h` 一致。
- 影响范围：仅上位机本地配置界面与 JSON 文件；不改变现有 DISCOVER/SET 报文协议；不影响下位机行为。配置目前只在本地生效，未下发设备。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；`channels.json` 经 `json.load` 校验含 8 条且 id 0..7；`load_channels()` 输出默认值正确；保存→加载往返测试（ch5 改为 TCP/9000/True）通过。
- 遗留风险 / 待办：配置只保存本地 JSON，未通过协议下发设备；固件侧无通道配置命令，`netch` 仍用编译期默认端口 50010/50011，界面修改不会影响设备；静态检查 4 处 ERROR 由记录 64 修复。
- 关联记录：61、62、64

### [64] 修复上位机通道配置的静态类型检查错误
- 时间：2026-12-08 15:19
- 类型：缺陷修复
- 触发来源：完成记录 63 后执行 `read_lints(["host/device_finder.py"])` 发现 4 个 ERROR
- 问题现象 / 需求描述：basedpyright 报 4 处 ERROR——Line 176「无法访问 int 类的 startswith 属性」、Line 177「str | int 不能传给 set.add(str)」、Line 541「int | str | bool 不能传给 StringVar.set(str)」、Line 543「int | str | bool 不能传给 BooleanVar.set(bool)」。
- 根本原因：
  - `socket.getaddrinfo()` 返回的 sockaddr 首元素被推断为 `str | int`，直接调用 `.startswith()` 并加入 `set[str]` 时类型不匹配。
  - `load_channels()` 返回 `list[dict[str, int | str | bool]]`，从 `self.channels[idx]` 取出的值为联合类型，直接传给 `StringVar.set()` / `BooleanVar.set()` 与形参类型不符。
- 改动位置：`host/device_finder.py` 的 `list_local_ips()`（约 176 行）、`_on_channel_select()`（约 541/543 行）
- 改动内容：
  - `ip = info[4][0]` → `ip = str(info[4][0])`
  - `self.ch_proto.set(c['proto'])` → `self.ch_proto.set(str(c['proto']))`
  - `self.ch_enable.set(c['enable'])` → `self.ch_enable.set(bool(c['enable']))`
  - `self.ch_port.set(str(c['port']))` 原已显式转换，保持不变。
- 影响范围：仅类型收窄，运行时行为不变（IPv4 地址本就是 str、proto 本就是 str、enable 本就是 bool）；不影响报文协议与其他模块。
- 验证方式：重新执行 `read_lints`，ERROR 由 4 降为 0（剩余 231 条均为 basedpyright 严格模式 warning，属原有代码缺少类型注解的风格问题）；`python -m py_compile device_finder.py` 退出码 0。
- 遗留风险 / 待办：231 条 warning 不影响运行，未处理以避免大范围改动；配置下发设备的协议仍未实现。
- 关联记录：63

### [65] 重新规划通道与 socket：通道 1~6 对应 socket 1~6
- 时间：2026-12-08 15:32
- 类型：重构优化
- 触发来源：用户「配置的选项其实只有 1-6 的通道，剩下的服务都是在最后的选项里面……发现服务和一个 DHCP 的服务中使用最后的 socket，这样前面的通道和 socket 就是一一对应的」；q-0「直接将所有的业务直接移动到最后的选项，配置的软件里面不用显示配置这个选项」；q-1「只保留 1~6 六个通道」
- 问题现象 / 需求描述：原规划为 sock0 发现、sock1 复用(DHCP/HTTP)、sock2~6 业务、sock7 冗余，逻辑通道编号与 socket 编号不对齐（NETCH_BIZ0 映射 sock2）；且 netch 通道把服务也当作逻辑通道，上位机需显示 8 项。用户要求只有通道 1~6 可配置且与 socket 1~6 一一对应，服务移到末尾 socket 且不在配置界面显示。
- 根本原因：通道枚举把服务通道（DISCOVER/SERVICE/SPARE）与业务通道混编，socket 映射未与通道号对齐。
- 改动位置：`Core/Inc/netch.h`、`Core/Src/netch.c`
- 改动内容：
  - `netch.h`：枚举由 8 项（DISCOVER/SERVICE/BIZ0~BIZ4/SPARE）改为 6 项 `NETCH_CH1~CH6`；`netch_svc_t` 精简为 `NETCH_SVC_NONE`/`NETCH_SVC_BIZ`；桥接宏改为 `NETCH_BRIDGE_A=NETCH_CH3`、`NETCH_BRIDGE_B=NETCH_CH4`（仍对应 sock3/sock4，端口 50010/50011 不变）；`netch_failover()` 说明改为"在当前 socket 上重启恢复"。
  - `netch.c`：`s_sock_map` 由 `{0,1,2,3,4,5,6,7}` 改为 `{1,2,3,4,5,6}`；`netch_failover()` 删除 spare 轮换逻辑，改为 `close` + `reset_io` + `open_socket` 原 socket 恢复；`netch_poll()` 删除 `i == NETCH_SPARE` 跳过判断；文件头注释同步更新。
- 影响范围：透传通道仍为 sock3/sock4，行为不变；`netch_open()` 调用方需用新枚举名（当前仅 main.c，已由桥接宏覆盖）；原 sock7 冗余能力取消，改为同 socket 重启恢复。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 `netch.c` 退出码 0；全文搜索确认旧枚举 `NETCH_DISCOVER/SERVICE/BIZ*/SPARE` 零残留；`read_lints` 无 error。
- 遗留风险 / 待办：同 socket 重启恢复期间该通道短暂不可用，与原 spare 轮换相比恢复方式变化，需实机验证；端口 50010/50011 仍为默认值待确认。
- 关联记录：61、62、66、67

### [66] sock7 服务复用：DHCP 优先、HTTP 避让
- 时间：2026-12-08 15:32
- 类型：功能新增
- 触发来源：承接记录 65 的 socket 重规划，sock1/sock2 让给通道后 HTTP 与 DHCP 需共用末尾 socket
- 问题现象 / 需求描述：原 HTTP 占 sock1、DHCP 占 sock2；通道 1~6 占用 socket 1~6 后两者须共享 sock7。但 `http_server_poll()` 与 `dhcp_poll()` 都会在 `SOCK_CLOSED` 时抢占 socket，若不做互斥会导致 DHCP 永远拿不到 socket 或 HTTP 无法启动。
- 根本原因：两个服务模块各自独立抢占同一 socket，缺少占用状态共享与避让机制。
- 改动位置：`Core/Inc/net_socket.h`、`Core/Inc/netcfg.h`、`Core/Src/netcfg.c`、`Core/Src/http_server.c`
- 改动内容：
  - `net_socket.h`：`NET_SOCK_HTTP`、`NET_SOCK_DHCP` 均由 1/2 改为 `7u`（服务复用位）；注释更新为"DHCP 启动时占用，完成后 HTTP 接管，不同时打开"。
  - `netcfg.h`：新增 `uint8_t netcfg_dhcp_busy(void)` 声明。
  - `netcfg.c`：`dhcp_start()` 开头若 sock7 非 `SOCK_CLOSED` 则先 `close` 并清 `g_dhcp_opened`（抢占复用位）；新增 `netcfg_dhcp_busy()`，在 DHCP 模式下且状态非 BOUND/FAILED 时返回 1。
  - `http_server.c`：`http_server_poll()` 开头增加 `if (netcfg_dhcp_busy() != 0u) return;`，DHCP 进行中完全避让 sock7。
- 影响范围：DHCP 模式下获取地址期间 HTTP 网页服务不可用，获取完成（BOUND/FAILED）后自动恢复；静态模式不受影响，HTTP 独占 sock7；发现服务 sock0 不受影响。
- 验证方式：`gcc -fsyntax-only -DSTM32F103xB` 对 `netcfg.c`/`http_server.c` 退出码 0；`read_lints` 无 error。
- 遗留风险 / 待办：运行中配置切到 DHCP 模式时 `dhcp_start()` 会强制关闭 HTTP 连接，正在访问的网页会中断；DHCP 租约续期逻辑未实现，后续若加入需再次核对复用位占用；未上板联调。
- 关联记录：65

### [67] 上位机通道配置改为 6 通道（CH1~CH6）
- 时间：2026-12-08 15:32
- 类型：重构优化
- 触发来源：用户 q-1「只保留 1~6 六个通道，表格只显示 6 个可配置通道，服务项从表格移除」
- 问题现象 / 需求描述：上位机配置表原有 8 行（DISCOVER/SERVICE/BIZ0..BIZ4/SPARE），其中服务项不应作为可配置通道出现；与固件新的 6 通道规划不一致。
- 根本原因：上位机通道常量与配置文件按旧 8 通道枚举生成。
- 改动位置：`host/device_finder.py`、`host/channels.json`
- 改动内容：
  - `device_finder.py`：`CHANNEL_NAMES` 由 8 项改为 `('CH1','CH2','CH3','CH4','CH5','CH6')`；`load_channels()` 默认 6 条、id 从 1 开始，默认仅通道 3/4 使能为 UDP 50010/50011，JSON 读取时 `idx = int(item['id']) - 1`；`_on_channel_select()`/`_apply_channel()` 改用 `ch_id - 1` 作数组下标。
  - `channels.json`：重写为 6 条 id 1~6 的 CH1~CH6 配置。
- 影响范围：配置表只显示 6 行；`save_channels()` 写出的 JSON 结构随之变为 6 条；服务 socket（sock0/sock7）不再出现在配置界面。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；`python -c` 加载 `channels.json` 输出 6 条且 id 1~6、CH3/CH4 为 50010/50011 使能；`load_channels()` 实测输出 6 条一致。
- 遗留风险 / 待办：本地配置仍未下发设备（协议未扩展）；无。
- 关联记录：63、65

### [68] 固件 netch 增加 TCP/UDP 客户端与服务端角色配置
- 时间：2026-12-08 16:21
- 类型：功能新增
- 触发来源：用户「现在是有了 TCP 和 UDP，可是没有关于客户端和服务端的配置」
- 问题现象 / 需求描述：通道配置已有 TCP/UDP 模式选择，但没有角色（Server/Client）配置；固件 `netch_cfg_t` 虽预留 `remote_ip/remote_port` 字段，`open_socket()` 却对 TCP 一律 `listen()`，无法实现主动连接远端的客户端通道。
- 根本原因：配置结构缺少 `role` 字段，且 TCP 分支无条件调用 `listen()`，无 Client 连接与断线重连逻辑。
- 改动位置：`Core/Inc/netch.h`、`Core/Src/netch.c`
- 改动内容：
  - `netch.h`：新增 `NETCH_ROLE_SERVER`/`NETCH_ROLE_CLIENT` 常量；`netch_cfg_t` 增加 `uint8_t role` 字段，`remote_ip`/`remote_port` 明确为 Client 模式目标。
  - `netch.c`：新增 `NETCH_CONNECT_RETRY_MS=1000u`；通道状态增加 `connect_tick`；`open_socket()` 按角色分支——TCP Server 调 `listen()`，TCP Client 调 `connect(sn, remote_ip, remote_port)`，UDP 保持固定对端预设；`netch_poll()` 增加 TCP Client 维护——`SOCK_ESTABLISHED` 清 `Sn_IR_CON` 并刷新计时，`SOCK_CLOSED` 按 1s 节流 `open_socket()` 重连，`SOCK_INIT` 等握手期间跳过普通故障检测；文件头注释同步补充角色说明。
- 影响范围：TCP 通道行为由角色决定，默认 `role=0`（Server）保持原 `listen()` 行为；UDP 通道不受角色影响，仍按是否有对端 IP 决定预设目标；无调用方需改动（新字段默认零值即 Server）。
- 验证方式：`gcc -fsyntax-only -w -DSTM32F103xB` 对 `netch.c` 退出码 0；`read_lints` 无 error。
- 遗留风险 / 待办：TCP Client 的 CON 中断在轮询中统一清除，若业务层需自己处理连接事件需再约定；断线重连间隔 1s 为经验值待实机调校；未上板联调；配置仍未下发设备（协议未扩展）。
- 关联记录：61、65、69

### [69] 上位机通道配置增加角色与远端地址
- 时间：2026-12-08 16:21
- 类型：功能新增
- 触发来源：用户「现在是有了 TCP 和 UDP，可是没有关于客户端和服务端的配置」
- 问题现象 / 需求描述：上位机通道配置表只有模式(TCP/UDP)、端口、使能，无法设置 Server/Client 角色，Client 模式所需的远端 IP/端口也无入口。
- 根本原因：`channels.json` 结构与界面字段只有 proto/port/enable，缺少角色与远端参数。
- 改动位置：`host/device_finder.py`、`host/channels.json`
- 改动内容：
  - `device_finder.py`：新增 `ROLE_TEXT=('Server','Client')` 与 `_valid_ip()`（IPv4 点分十进制校验，非法返回 None）；`load_channels()` 默认 6 条增加 `role='Server'`、`remote_ip='0.0.0.0'`、`remote_port=0`，读取时校验角色∈ROLE_TEXT、IP 合法、端口 0..65535 才覆盖；表格列扩展为 ID/通道/模式/角色/端口/远端IP/远端口/使能；编辑区增加角色 Combobox 与远端 IP/端口输入；`_render_channels()`/`_on_channel_select()`/`_apply_channel()` 纳入新字段并对远端 IP 与端口做校验；`save_channels()` 备注更新。
  - `channels.json`：6 条配置均补上 `role`、`remote_ip`、`remote_port` 字段，默认值与固件一致。
- 影响范围：配置表列数增加；保存的 JSON 结构新增三个字段；旧 JSON 缺字段时 `load_channels()` 用默认值补齐，向后兼容。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；实测 `load_channels()` 输出 6 条且含角色/远端字段；`_valid_ip('192.168.1.2')` 通过、`_valid_ip('999.1.1.1')` 返回 None；`read_lints` 无 error。
- 遗留风险 / 待办：角色配置仅本地保存，未下发设备；Client 模式的实际连接行为依赖固件记录 68，需联机验证。
- 关联记录：67、68

### [70] 调整上位机界面比例，通道配置完整显示
- 时间：2026-12-08 16:26
- 类型：重构优化
- 触发来源：用户「上位机的比例不合适，最后的配置选项都没有显示完整。而且每次打开都需要拖动，设备列表显示的区域太大了」
- 问题现象 / 需求描述：窗口固定 `1120x520` 偏小；右侧配置区固定 330px，装不下 8 列通道表（列宽合计 394px）与两行编辑区，底部内容被裁切；左侧设备列表 `height=18` 且 `expand=True`，占据过多垂直空间，每次打开需拖动窗口才能看到完整配置。
- 根本原因：窗口尺寸硬编码且偏小；左右分栏用 pack + 固定宽度 + 左侧 expand，导致空间分配失衡；右侧内容宽度超出固定容器。
- 改动位置：`host/device_finder.py`（`App.__init__`、`App._build_ui`）
- 改动内容：
  - `__init__()`：窗口尺寸改为按屏幕自适应——宽 `min(1400, max(1180, 屏宽*0.92))`、高 `min(860, max(720, 屏高*0.88))`，窗口居中，并设 `minsize(1180,700)`。
  - `_build_ui()`：`main` 改用 grid，列权重 3:2（设备列表:配置区）、行权重 1；左侧 `tree` 行数由 18 减到 12，用 grid 占满左侧；右侧取消固定宽度 330 与 `pack_propagate(False)`，改 grid 占满右列；右侧内部 `cfg`/`ch` 用 grid（上固定高度、下占满剩余），`ch` 内表格/编辑区/按钮也统一改 grid，消除 pack/grid 混用风险。
- 影响范围：仅界面布局，不改变任何配置数据、协议与业务逻辑；窗口在 ≥1180x700 屏幕上能一次显示完整配置，小屏按最小尺寸可能仍需少量滚动。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；stub 掉网络操作后实际构建 UI 并 `update()` 成功，窗口实测 1324x792、通道表 8 列、设备列表 12 行；`read_lints` 无 error。
- 遗留风险 / 待办：极小屏（<1180x700）受 `minsize` 限制可能需滚动；未做多分辨率人工视觉复核，仅验证了运行时构建成功与关键尺寸。
- 关联记录：67、69

### [71] 修复 TCP 通道无法建立连接的状态机缺陷
- 时间：2026-12-08 16:37
- 类型：缺陷修复
- 触发来源：用户「现在改了通道的模式之后，发现 TCP 的 socket 并没有办法建立连接」
- 问题现象 / 需求描述：把通道模式改为 TCP 后，socket 无法建立/维持连接。
- 根本原因：`netch_poll()` 中 TCP 分支只处理了 Client 的 `SOCK_ESTABLISHED`/`SOCK_CLOSED`，Server/Client 进入 `SOCK_CLOSE_WAIT` 时无任何处理，socket 卡死无法重建；且 TCP Client 未校验远端 IP/端口，默认 `0.0.0.0:0` 直接下发 `connect()` 必然失败。
- 改动位置：`Core/Src/netch.c`（`open_socket()`、`netch_poll()`）
- 改动内容：
  - `open_socket()`：TCP Client 模式下先校验远端 IP 非全 0 且 `remote_port != 0`，否则返回失败码 1，避免无效 connect。
  - `netch_poll()`：TCP 分支改为 Server/Client 通用状态机——`SOCK_ESTABLISHED` 清 `Sn_IR_CON` 并刷新计时；`SOCK_CLOSE_WAIT`/`SOCK_CLOSED` 在 1s 节流后 `close` + `reset_io` + `open_socket()` 按角色重建（Server 走 listen、Client 走 connect）；`SOCK_INIT`/`SOCK_LISTEN` 保持等待；TCP 通道统一 `continue`，不再落入下方通用故障切换。
- 影响范围：仅固件 TCP 通道连接行为；UDP 通道与透传逻辑不变；现有 main.c 通道仍为 UDP，不受影响。
- 验证方式：`gcc -fsyntax-only -w -DSTM32F103xB` 对 `netch.c` 退出码 0；`read_lints` 无 error。
- 遗留风险 / 待办：未上板联调，TCP 握手、CLOSE_WAIT 重建、1s 重连间隔需实机验证；上位机通道配置仍未下发设备——若期望在界面改 TCP 后设备生效，需另加配置下发协议，本次未涉及。
- 关联记录：68、69

### [72] 实现通道配置下发协议 SET_CH 与 Flash 持久化
- 时间：2026-12-08 16:58
- 类型：功能新增
- 触发来源：用户确认「实现完整下发+持久化（固件新增 SET_CH 消息解析并写 devcfg Flash，上位机加“下发通道配置”按钮；断电后配置保留）」；背景是用户在上位机改 TCP 后设备无反应，经代码证据确认配置从未下发。
- 问题现象 / 需求描述：上位机通道配置（含 TCP/UDP、角色、端口、远端）仅存本地 JSON，`discover()`/`save_config()` 只发 MSG_DISCOVER/MSG_SET_ALL，固件 REPLY 与 devcfg 均无通道字段，main.c 硬编码 UDP。结果：界面改 TCP 后设备仍跑 UDP，断电重启也不保留，TCP 客户端连不上、服务端无客户端连入。需求：下发通道配置到设备、写 Flash、断电保留。
- 根本原因：协议层缺少 SET_CH 消息、devcfg 缺少通道字段、上电初始化未从持久化配置加载通道。
- 改动位置：
  - 固件：`Core/Inc/devcfg.h`、`Core/Src/devcfg.c`、`Core/Src/discovery.c`、`Core/Src/main.c`
  - 上位机：`host/device_finder.py`
- 改动内容：
  - `devcfg.h`：新增 `devcfg_ch_t`（11B：proto/role/port/remote_ip[4]/remote_port/enable）与 `DEVCFG_CH_COUNT=6`、proto/role 常量；`devcfg_t` 末尾 crc 之前增加 `ch[6]`；新增 `devcfg_set_ch()`。
  - `devcfg.c`：DEVCFG_VERSION 升 2（旧 v1 数据失效回默认）；默认配置中 CH3/CH4 为 UDP Server 50010/50011 使能，与上位机 channels.json 一致；实现 `devcfg_set_ch()` 安全拷贝。
  - `discovery.c`：新增 MSG_SET_CH=7、payload 长度常量 66B（6×11B）；新增 `discovery_send_ack_result()` 带结果 ACK，原 `discovery_send_ack()` 复用它；新增 `discovery_ch_apply()` 解析 6 通道→写 devcfg→devcfg_save()→关闭所有通道→按新配置 netch_open；新增 `discovery_on_set_ch()`；注册表增加 SET_CH 行（TARGET_EXACT，min=max=66）。
  - `main.c`：上电通道初始化由硬编码 UDP 改为遍历 `devcfg_get()->ch[]`，按 enable 与 proto/role 调 netch_open，再 bridge_start。
  - `device_finder.py`：新增 MSG_SET_CH=7、CH_PROTO/CH_ROLE 映射；新增 `_apply_channels_to_device()` 用 `struct.pack('>BBH4sHB')` 组 66B payload 广播下发并设 pending_set 等 ACK；通道区“保存配置文件”按钮旁增加“下发到设备”按钮；用显式 str/int 转换消除联合类型 lint 错误。
- 影响范围：devcfg 结构变大（仍在 1KB 页内），版本升级会使旧 Flash 配置失效并回默认（含网络参数，需重新配置）；固件新增一种 UDP 配置消息，旧上位机不受影响；通道配置下发后即时重建通道并持久化，断电保留。
- 验证方式：`gcc -fsyntax-only -w -DSTM32F103xB` 对 devcfg.c/discovery.c/netch.c/main.c 退出码 0；`python -m py_compile device_finder.py` 退出码 0；SET_CH payload 实测 66B 与固件 `DISC_SET_CH_LEN` 一致；UI stub 构建成功、`_apply_channels_to_device` 存在；`read_lints` 对改动文件 error 数 0。
- 遗留风险 / 待办：未上板联调，SET_CH 下发/ACK/Flash 写入/通道重建全链路需实机验证；devcfg 版本升 2 导致旧配置（含网络参数）一次性丢失，需重新下发 SET_ALL；REPLY 仍未回报通道配置，上位机无法回读实际通道状态，只能靠 ACK 确认；TCP 通道的 CLOSE_WAIT 重建仍依赖记录 71 的修复，需一并验证。
- 关联记录：68、69、70、71

### [73] 上位机布局改为 place 自由模式并建立坐标参考文档
- 时间：2026-12-09 11:59
- 类型：重构优化
- 触发来源：用户「想使用第三种排布模式自由模式，就是使用坐标和大小来约定；排布数据保存在 MD 文件做参考；MD 修改不作为程序数据源，只作为 AI 修改源码的依据」；确认项：自适应窗口+相对坐标、文档放 `host/UI_LAYOUT.md`、只改布局功能不变。
- 问题现象 / 需求描述：当前界面用 grid 网格隔断布局（记录 70 引入），用户希望改为 place 自由模式——用坐标和大小约定控件位置，并建 MD 文档记录坐标，防止位置被改乱、保证生成稳定；程序运行时不读 MD，仅 AI 改源码时参考。
- 根本原因：grid 布局由容器权重与行列决定位置，无法用显式坐标固定；需要一个稳定的、可审计的坐标来源供 AI 维护。
- 改动位置：`host/device_finder.py`（`App._build_ui`）、新增 `host/UI_LAYOUT.md`
- 改动内容：
  - `device_finder.py`：`_build_ui()` 全部控件由 pack/grid 改为 `place()`。大区域用相对坐标（bar `relwidth=1.0`、main `relx=0/rely=0/relwidth=1.0/relheight=1.0` + 像素偏移、left 0.60/right 0.40、status `rely=1.0` 贴底）；控件本体用固定像素宽高（工具栏按钮、参数区各行、通道表格与编辑区、按钮行）。所有变量名、事件绑定、数据逻辑、`self._render_channels()` 调用完全保留。
  - `UI_LAYOUT.md`（新建）：记录窗口基准（宽 clamp(1180,屏宽×0.92,1400)、高 clamp(720,屏高×0.88,860)）、层级结构、每个控件的 relx/rely/x/y/relwidth/relheight/width/height 表格、变更规则（先改文档再改源码、运行时不读文件、验证两种尺寸不越界）。
- 影响范围：仅界面布局方式，配置数据、协议、网络逻辑不变；窗口仍自适应屏幕，大区域随缩放，控件尺寸固定。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；`read_lints` error 数 0；stub 网络后实际构建 UI，窗口 1324×792，根级 3 个控件全部 `place` 管理，状态栏 y=762 高 28 贴底，tree 与 ch_tree 定位正常。
- 遗留风险 / 待办：未在极小屏（1180×700）和多分辨率下人工视觉复核，仅验证了运行时构建与关键坐标；place 固定像素控件在窗口缩到最小时可能出现编辑区右侧控件贴近边界，需实机确认。
- 关联记录：70、72

---

### [74] 上位机设备列表精简展示列并统一 session/seq 自增
- 时间：2026-12-09 16:03
- 类型：重构优化
- 触发来源：用户需求摘要「设备列表去掉端口、工作模式两列并清理冗余；session/seq 自增逻辑多处重复，统一收口」
- 问题现象 / 需求描述：
  - 设备列表 Treeview 原含「端口 / 工作模式」两列，对用户无展示价值（回复帧的 port/mode 仅协议占位），需移除并同步更新渲染与应答解析。
  - 与端口/工作模式对应的 `MODE_TEXT` 常量失去引用，成为死代码。
  - `session`、`seq` 自增（含 32/16 位回绕）在 `discover`、`save_config`、`_apply_channels_to_device` 三处重复，易漏改导致计数错位。
- 根本原因：设备列展示项与协议字段解耦不彻底；计数器自增逻辑散落多处未收口。
- 改动位置：`host/device_finder.py`（常量区、`_build_ui`、`_next_seq`、`_on_reply`、`_render`、`discover`、`save_config`、`_apply_channels_to_device`）
- 改动内容：
  1. 设备列表列由含 port/mode 的 9 列精简为 7 列：`cols = ('no','name','mac','ip','port','mode','fw','status','last')` → `('no','name','mac','ip','fw','status','last')`；`widths` 与表头文本同步删除「端口 / 工作模式」；`_render()` 的 `values` 元组移除 `d['port']`、`d['mode']`。
  2. `_on_reply()`：`struct.unpack(REPLY_FMT, ...)` 中 port/mode 改为丢弃占位 `_port`、`_mode`；`self.devices[mac]` 不再写入 `port`/`mode` 键。
  3. 删除无引用常量 `MODE_TEXT`。
  4. 新增 `_next_seq()` 统一自增：
     ```
     def _next_seq(self):
         self.session = (self.session + 1) & 0xFFFFFFFF
         self.seq = (self.seq + 1) & 0xFFFF
         return self.session, self.seq
     ```
     `discover`、`save_config`、`_apply_channels_to_device` 三处原先各自执行 `self.session = (self.session + 1) & 0xFFFFFFFF; self.seq = (self.seq + 1) & 0xFFFF` 改为调用 `self._next_seq()`；`build_frame(..., self.session, ..., self.seq, ...)` 读取顺序不变。
- 影响范围：设备列表展示列与渲染/应答解析；三个消息发送点的计数器语义（行为不变，仅收口）；协议帧、网络逻辑、通道配置逻辑不变。
- 验证方式：`python -m py_compile device_finder.py` 退出码 0；`read_lints` error 0；打桩 `_open_socket`/`discover`/`_poll` 后构建 Tkinter UI 成功，`COLS ('no','name','mac','ip','fw','status','last')`，调用 `_next_seq()` 后 session、seq 各 +1（`SEQ_OK True`）。
- 遗留风险 / 待办：未在真实设备上复核列表列宽与发现流程视觉观感；`REPLY_FMT` 仍按 42B 解析以兼容旧协议，port/mode 字段保留解析但不再展示，属预期。
- 关联记录：73

---

### [75] 选中设备时定向查询并回填最新配置
- 时间：2026-12-09 16:03
- 类型：功能新增
- 触发来源：用户需求「点击列表中的设备时，确保右侧配置选项里的内容是最新获取到的设备配置」
- 问题现象 / 需求描述：点选设备后，右侧「参数配置」区的 IP/掩码/网关/名称/IP 模式只读取本地缓存 `self.devices` 里的旧值（`_show_detail` 仅从缓存取数），不会主动向设备重新查询。若设备配置在别处已变更，或缓存是较早的广播发现结果，右侧显示的可能不是设备当前最新配置。
- 根本原因：`_on_select` 只调用了 `_show_detail(mac)`，而 `_show_detail` 是纯读缓存；选中动作缺少一次「向目标设备请求最新状态」的主动查询。
- 改动位置：`host/device_finder.py`（`__init__`、新增 `_query_device`、`_on_select`、`_on_reply`）
- 改动内容：
  1. `__init__` 新增实例字段 `self.pending_query = None`，记录待回填的定向查询 `(session, mac)`。
  2. 新增 `_query_device(mac)`：把 `mac` 转成 6 字节 target，`_next_seq()` 后以 `build_frame(MSG_DISCOVER, session, target, HOST_MAC, seq)` 发定向 DISCOVER，并 `self.pending_query = (session, mac)`；发送失败时清空 `pending_query` 并提示。固件对「非广播且非本机 MAC」的 DISCOVER 不做应答，故只有目标设备回复。
  3. `_on_select` 在 `self._show_detail(mac)` 之后追加 `self._query_device(mac)`：点选即先填缓存值（秒级反馈），随即发定向查询，最新 REPLY 到达后再覆盖为真实值。
  4. `_on_reply` 在 `self._render()` 之后：若 `pending_query` 非空且 `frame['session']` 与 MAC 均匹配，则清空 `pending_query` 并调用 `self._show_detail(mac)` 回填最新配置。
- 影响范围：`discover()` 广播发现逻辑不变；仅新增点选后的定向查询。定向 DISCOVER 的 REPLY 仍会走 `_on_reply` 更新 `self.devices` 并刷新列表，行为与广播发现一致。`save_config`、`_apply_channels_to_device`、协议帧、固件 `discovery.c` 均无改动。
- 验证方式：`python -m py_compile` 退出码 0；`read_lints` 无 error（仅既有 basedpyright 类型标注告警）；打桩后冒烟测试：`QUERY_TARGET_OK True`（target 等于该设备 MAC）、session 递增、`pending_query` 记录正确；用匹配 session 的 REPLY 触发 `_on_reply` 后 `IP=192.168.97.200 / SN / GW / NAME=测试设备 / MODE=静态` 均正确回填、`pending_query` 清除、`selected_mac` 正确；session 不匹配的 REPLY 不会误清除查询状态（`STILL_PENDING_AFTER_MISMATCH True`）。
- 遗留风险 / 待办：未在真实设备上验证定向 DISCOVER 的应答时效与「点选后短暂显示缓存值、随后刷新为最新值」的视觉观感；若设备离线，`pending_query` 会残留至下次点选/下次广播 REPLY 命中，属预期（无超时清理机制）。
- 关联记录：74

---

### [76] 通道配置重构为单一 mode 字段并精简界面
- 时间：2026-12-09 16:03
- 类型：重构优化
- 触发来源：用户需求「配置界面布局协调（消除空缺与截断）；通道列表只显示通道号/模式/使能，详情选中后才显示、未选中空白；模式与角色合并为 UDP / TCP SER / TCP CLI 三种，后续可能加 HTML」
- 问题现象 / 需求描述：
  - 界面布局不协调：参数配置区「保存配置」按钮被通道配置分组框截断；通道表格下方与远端口行下方存在大片空白；右侧配置区贴近窗口右边框。
  - 通道表格原含 8 列（ID/通道/模式/角色/端口/远端IP/远端口/使能），信息过载，用户希望列表只保留通道号、模式、使能三列，其余详情在选中通道后于参数区显示。
  - 通道「模式」与「角色」是两个独立下拉，实际合法组合只有 UDP、TCP+Server、TCP+Client 三种，存在语义模糊（如 UDP+Client）与冗余。
- 根本原因：通道配置的数据模型用 `proto`+`role` 两个字段表达（底层 W5500 socket API 需要这两维），但用户视角是单一「模式」概念；界面把全部字段平铺展示，未做「列表摘要 + 详情面板」分层。
- 改动位置：
  - `host/device_finder.py`（常量区、`load_channels`、`save_channels`、新增 `_mode_from_item`/`mode_text`/`mode_to_proto_role`、`_build_ui` 通道区、`_render_channels`、新增 `_clear_channel_edit`、`_on_channel_select`、`_apply_channel`、`_apply_channels_to_device`）
  - `host/channels.json`（v1 → v2，字段 `proto`/`role` → `mode`）
  - `Core/Inc/devcfg.h`、`Core/Src/devcfg.c`、`Core/Src/discovery.c`、`Core/Src/main.c`（固件 `devcfg_ch_t` 用 `mode` 替换 `proto`+`role`）
- 改动内容：
  1. 上位机定义 `CH_MODE_UDP=0 / CH_MODE_TCP_SER=1 / CH_MODE_TCP_CLI=2`，`CH_MODE_TEXT`、`CH_MODE_BY_NAME`、`MODE_TEXT=('UDP','TCP SER','TCP CLI')`；`mode_to_proto_role()` 完成 mode→(proto,role) 映射（供协议层使用）。
  2. `channels.json` 版本升到 2，通道项 `proto`/`role` 合并为 `mode`（CH3=1 TCP SER、CH4=2 TCP CLI、其余 0 UDP）；`load_channels` 兼容旧格式（`_mode_from_item` 把旧 proto+role 换算成 mode），`save_channels` 写新格式。
  3. 通道表格列精简为 `('id','name','mode','en')`，宽度 (36,70,110,60)；模式列显示 `mode_text(mode)` 的文本。
  4. 新增 `ttk.LabelFrame('通道参数')` 编辑面板，`_clear_channel_edit()` 在未选中时清空端口/远端IP/远端口/使能（模式回默认 UDP）；`_on_channel_select` 选中后回填详情，取消选中时清空。
  5. 编辑区控件调整：模式用单一下拉（`MODE_TEXT` 三项）替换原「模式+角色」两个下拉；端口/远端IP/远端口/使能/应用按钮重排为两行，放在通道参数面板内。
  6. `_apply_channel` 用 `CH_MODE_BY_NAME.get(self.ch_mode.get())` 取 mode；`_apply_channels_to_device` 用 `struct.pack('>BH4sHB', mode, port, ip, rport, en)`（通道项由 11B 缩为 10B）。
  7. 固件：`devcfg_ch_t` 用 `mode`（`DEVCFG_CH_MODE_UDP/TCP_SER/TCP_CLI`）替换 `proto`+`role`；`devcfg_default` 通道默认值改为 `mode`；`discovery.c` 的 `DISC_CH_ENTRY_LEN` 11→10，`discovery_ch_apply` 按 `mode[1] port[2] ip[4] rport[2] en[1]` 解码并映射到 `netch_cfg_t.proto/role`；`main.c` 通道加载同样按 mode 映射。
- 影响范围：通道配置的数据结构（json / devcfg / SET_CH 协议帧）统一为 mode 单字段；`netch_cfg_t` 与 W5500 socket API 仍保留 proto+role 两维（硬件接口决定，仅在上层收敛为 mode）。协议 SET_CH 通道项长度 11B→10B，需与固件同版本同步更新；旧 Flash 里存的 11B×6 通道配置与新固件不兼容（版本号未升，需重新下发或擦除 Flash）。
- 验证方式：上位机 `py_compile` 退出码 0、`read_lints` error 0；UI 冒烟测试通过：`CH_COLS ('id','name','mode','en')`、`MODE_TEXT ('UDP','TCP SER','TCP CLI')`、未选中时参数区空白、选中 CH4 正确回填 `TCP CLI/5044/192.168.97.122/6888/True`；load/save 往返正确（CH3=1、CH4=2、无 proto/role 残留字段）。固件 `gcc -fsyntax-only` 对 `devcfg.c`/`discovery.c`/`main.c` 均退出码 0（仅 core_cm3.h 既有 cast 警告与 main.c 既有 memset/memcpy 隐式声明警告，均非本次引入）。
- 遗留风险 / 待办：未在真实设备验证 SET_CH 新帧（10B 通道项）的收发与 Flash 持久化；旧版固件/旧 Flash 与新协议不兼容（需同步刷固件并重新下发通道配置）；`netch.c` 第 39 行 `netch_chan_t.proto` 运行时字段疑似从未赋值但第 228/362 行被读取（预先存在的隐患，未在本次处理）；「HTML」模式尚未加入，后续可按需扩展 `CH_MODE_HTML`。
- 关联记录：63、67、69、72

---

### [77] 协议升 v3：REPLY 上报通道数，通道区跟随选中设备
- 时间：2026-12-09 16:03
- 类型：功能新增
- 触发来源：用户需求「没有设备信息时通道区应空白；每台设备启用的通道数量不固定，取决于设备实际开启了多少通道（由固件编译期宏决定，而非运行时 enable）」
- 问题现象 / 需求描述：原通道配置是启动时从 `channels.json` 读取的固定 6 路，与具体设备无关；未选中设备时通道区也始终显示 6 路；不同设备即使编译期通道能力不同，上位机也无法得知，一律显示 6 路。
- 根本原因：通道数量是固件编译期常量（`DEVCFG_CH_COUNT=6`），但 REPLY 未上报该能力，上位机只能硬编码 6 路；通道数据源是全局 `channels.json` 而非设备。
- 改动位置：
  - `host/device_finder.py`（版本常量与校验、`REPLY_CH_HDR_FMT`/`CH_ENTRY_FMT`、`_on_reply`、`_show_detail`、新增 `_set_channels`、`_render_channels`、`_on_select`、`_apply_channels_to_device`、删除 `load_channels`/`save_channels`/`_mode_from_item`/`CHANNEL_FILE` 及 `json`/`os` import）
  - `Core/Src/discovery.c`（版本宏、`discovery_calc`、`discovery_parse`、`discovery_on_discover`、缓冲区大小、通道扩展段宏）
- 改动内容：
  1. 协议版本 v2→v3：上位机 `VERSION_V1=1/VERSION_V2=2/VERSION=3`；`_calc` 与固件 `discovery_calc` 把 v3 纳入 CRC16 分支；`parse_frame`/`discovery_parse` 接受 v1/v2/v3。
  2. REPLY 尾部新增通道扩展段（仅 v3 固件写入）：`ch_count[1]` + 每路 `mode[1] port[2] ip[4] rport[2] en[1]`（10B，与 SET_CH 通道项一致）。固件 `discovery_on_discover` 用 `devcfg_get()` 上报 `DEVCFG_CH_COUNT` 及全部通道；`DISCOVERY_BUF_SIZE` 128→160（REPLY 总长 28+51+1+60=140B）。
  3. 上位机 `_on_reply` 解析尾部通道段，写入 `devices[mac]['ch_count']` 与 `['channels']`（列表，每项含 id/name/mode/port/remote_ip/remote_port/enable）；按长度容错，旧固件无通道段则 `ch_count=0`、`channels=[]`。
  4. 通道区完全跟随选中设备：`self.channels` 初始化为空 `[]`；`_show_detail(None)` 时 `_set_channels([])` 清空；选中设备时 `_set_channels(d['channels'])` 渲染；`_on_reply` 更新当前选中设备通道后 `_set_channels` 同步。`_render_channels` 空列表时清空表格并 `_clear_channel_edit()`。
  5. 移除「保存配置文件」按钮与 `load_channels`/`save_channels`/`_mode_from_item`/`CHANNEL_FILE` 死代码（通道不再来自本地文件）；`_apply_channels_to_device` 下发当前设备通道，文案改为动态通道数，空通道时提示。
- 影响范围：协议 v3 的 REPLY 帧格式（新增可变长通道段）；上位机通道区数据流由「全局文件」改为「设备上报」；固件 REPLY 构造。`SET_CH` 仍按设备通道下发。旧固件（v2）不写通道段，上位机按长度容错仍可显示设备基础信息，但通道区为空。
- 验证方式：上位机 `py_compile` 退出码 0、`read_lints` error 0；UI 冒烟测试通过：无设备时 `channels=[]`/表格 0 行；构造 3 路通道设备 REPLY 后 `ch_count=3`、选中后表格 3 行（CH1 UDP / CH2 TCP SER / CH3 TCP CLI）、取消选中后表格 0 行且 `channels=[]`。固件 `gcc -fsyntax-only` 对 `devcfg.c`/`discovery.c`/`main.c` 无 error。
- 遗留风险 / 待办：未在真实设备验证 v3 REPLY 通道段收发与不同通道数设备的上报；旧 v2 固件与新上位机互通时通道区为空（预期）；`channels.json` 文件保留于磁盘但不再被读取，是否删除待用户确认；`CHANNEL_NAMES` 仅 6 个名，若设备通道数>6 会回退为 `CH{i+1}`（当前固件 `DEVCFG_CH_COUNT=6`，暂不会超）。
- 关联记录：74、75、76

---

### [78] 取消自动轮询广播并修复保存配置按钮显示
- 时间：2026-12-09 16:03
- 类型：缺陷修复 / 重构优化
- 触发来源：用户需求「不用总在上位机中查询数据，只在需要获取的时候查询一次即可，不用一直刷新；参数配置里的保存配置按钮没有显示完整」
- 问题现象 / 需求描述：
  - 上位机启动即自动广播 `discover()`，且 `_poll` 每 3 秒按「自动(3s)」复选框自动再次广播，导致不断刷新查询设备。
  - 参数配置区的「保存配置」按钮被通道配置分组框遮挡，只显示上半截。
- 根本原因：
  - `_poll` 末尾 `if self.auto.get(): self.discover()` + `root.after(3000, ...)` 造成周期广播；`__init__` 末尾 `self.discover()` 启动即广播。
  - 参数配置区 `cfg` 高度固定 208，但内部按钮 `y=176 + height 28 = 204`，叠加 LabelFrame 边框后空间不足，按钮底部被下方通道配置区（`y=220`）覆盖。
- 改动位置：`host/device_finder.py`（`__init__`、`_poll`、`_build_ui` 工具栏与参数配置区/通道配置区高度）
- 改动内容：
  1. `_poll`：删除 `if self.auto.get(): self.discover()`，`root.after(3000, ...)` 改为 `root.after(200, ...)`，仅保留收包处理（REPLY/ACK），不再主动广播。
  2. `__init__`：删除末尾 `self.discover()`，启动不再自动广播。
  3. `_build_ui`：删除「自动(3s)」复选框及 `self.auto`；「发现设备」按钮保留（手动一次性查询）。
  4. 参数配置区 `cfg` 高度 208→216，通道配置区起始 `y=220→228`、`height=-224→-232`，保证「保存配置」按钮（底边 204）完整显示。
- 影响范围：仅上位机查询节奏与界面布局；`_on_nic_change` 中的 `discover()`（切换网卡后手动重新发现）与点选设备时的 `_query_device`（定向查询）保留，仍属「需要时查询一次」。固件、协议均无改动。
- 验证方式：`python -m py_compile` 退出码 0；`read_lints` error 0；UI 冒烟测试：启动后 `DISCOVER_CALLS_ON_INIT 0`（不再自动广播）；`place_info` 显示按钮相对 cfg `y=176 + height 28 = 204 ≤ cfg height 216`，`FITS`（按钮完整显示）。
- 遗留风险 / 待办：未在真实设备验证「手动点发现设备」与「点选设备定向查询」的实际交互体验；`_poll` 的 `after(200)` 为收包处理节拍，若未来要省资源可改事件驱动，当前 200ms 开销可忽略。
- 关联记录：74、75、77

---

### [79] 修复点选设备后反复定向查询导致界面卡死
- 时间：2026-12-09 16:03
- 类型：缺陷修复
- 触发来源：用户报告「点选列表中的设备、获取到数据之后就卡死了」，并附 Ctrl+C 中断时的 traceback（中断命中 `_on_select` 的 `self.tree.selection()`）
- 问题现象 / 需求描述：点选设备后界面卡死（看似无响应），用户需 Ctrl+C 强停。
- 根本原因：形成「查询→应答→渲染→重选→再查询」的无限循环：
  1. 点选设备 → `_on_select` → `_query_device(mac)` 发定向查询。
  2. 设备 REPLY 到达 → `_on_reply` → `_render()`。
  3. `_render()` 对当前选中设备执行 `self.tree.selection_set(item)`（保持高亮），该操作触发 `<<TreeviewSelect>>` 事件 → 再次进入 `_on_select`。
  4. `_on_select` 每次都无条件 `_query_device(mac)`，`_next_seq()` 递增 session 后又发新查询，设备持续应答，循环不断。
  之前 `after(3000)` 的轮询节奏较慢稀释了此循环，本会话将 `_poll` 改为 `after(200)` 后循环更密集，卡死更明显。
- 改动位置：`host/device_finder.py`（`_on_select`）
- 改动内容：`_on_select` 中在调用 `_show_detail(mac)` 前先取 `changed = (mac != self.selected_mac)`，仅当选中设备**发生变化**时才 `_query_device(mac)`。`_render` 程序化重选（`selection_set`）时 `mac` 与 `self.selected_mac` 相同，`changed=False`，不再发查询，打破循环。
- 影响范围：仅上位机 `_on_select` 的查询触发条件；点选新设备仍会定向查询一次（符合「需要时查询一次」），同设备重复触发（含 `_render` 重选）不再查询。固件、协议无改动。
- 验证方式：`python -m py_compile` 退出码 0；`read_lints` error 0；冒烟测试：首次点选 `_query_device` 调用 1 次，随后 REPLY 到达触发 `_render`/`_on_select` 重选后调用次数仍为 1（`QUERIES_AFTER_REPLY 1`、`QUERIES_AFTER_RESELECT 1`），无重复查询。
- 遗留风险 / 待办：未在真实设备上复现原始卡死并确认修复后流畅；若未来需要「同设备再次点选强制刷新」，可另加显式「刷新」按钮而非依赖选中事件。
- 关联记录：75、78

---

### [80] 选择 DHCP 时禁用 IP/掩码/网关输入框
- 时间：2026-12-09 16:03
- 类型：功能新增
- 触发来源：用户需求「上位机中如果选择了 DHCP 就不应该能配置 IP 地址了，只能查看获取到的地址信息」
- 问题现象 / 需求描述：选择 DHCP 后，IP/掩码/网关输入框仍可编辑，用户可能误改这些应由 DHCP 服务器下发的参数。
- 根本原因：IP/掩码/网关输入框未随「IP 模式」联动禁用；`ip_mode` 下拉切换时无状态联动逻辑。
- 改动位置：`host/device_finder.py`（`_build_ui`、新增 `_on_ip_mode_change`）
- 改动内容：
  1. `_build_ui`：保存 IP/掩码/网关三个输入框的引用为 `self.ip_entry`/`self.sn_entry`/`self.gw_entry`；给 `self.ip_mode` 加 `trace_add('write', self._on_ip_mode_change)`。
  2. 新增 `_on_ip_mode_change`：根据 `ip_mode` 是否为「动态(DHCP)」设置三个输入框 `state` 为 `disabled` 或 `normal`。
  3. `_show_detail` 里 `ip_mode.set(...)` 会触发 trace，自动联动禁用/启用；DHCP 模式下输入框仍显示设备上报的地址（`d['ip']`/`d['sn']`/`d['gw']`），但不可编辑。
- 影响范围：仅上位机 IP 模式切换时的输入框状态；`save_config` 下发逻辑不变（DHCP 模式下 IP 字段仍携带当前显示值作为静态回退参数，符合固件 `netcfg_apply` 语义）。固件、协议无改动。
- 验证方式：`python -m py_compile` 退出码 0；`read_lints` error 0；UI 冒烟测试：初始 `normal`；切「动态(DHCP)」后 `disabled`；切回静态后 `normal`；选中 DHCP 设备后 `disabled` 且 IP 显示 `192.168.97.55`。
- 遗留风险 / 待办：未在真实设备验证 DHCP 模式下保存配置（回退参数）的实际下发；DHCP 获取失败的设备 IP 显示 `0.0.0.0`（禁用态），属预期。
- 关联记录：75

---

### [81] 修复 DHCP 客户端获取不到 IP 的三处缺陷
- 时间：2026-12-09 16:03
- 类型：缺陷修复
- 触发来源：用户报告「单片机 DHCP 获取不到 IP 地址，网络环境没有问题」
- 问题现象 / 需求描述：单片机配置为 DHCP 模式后无法获取 IP。
- 根本原因：`netcfg.c` 的 DHCP 客户端存在三处缺陷：
  1. **DISCOVER 报文 flags 未置广播标志位**：`dhcp_build()` 对 `p[10]`（flags）保持 0。DHCP 规范要求客户端在尚无 IP 时发 DISCOVER 须置广播位（0x8000），要求服务器广播回复；否则严格的路由器/服务器会单播回复到 `ciaddr`（0.0.0.0），客户端收不到 OFFER。
  2. **上电即 DHCP 时 SIPR 未清零、状态误报 READY**：`netcfg_init()` 的 DHCP 分支只调用 `dhcp_start()`，未像 `netcfg_apply()` 的 DHCP 分支那样 `setSIPR(0)` 并清 `g_cfg.ip`；且 `g_cfg.status` 恒为 `NETCFG_ST_READY`，导致发现应答误报「正常」而非「DHCP 获取中」。
  3. **DHCP 报文缓冲偏小**：`DHCP_PKT_SIZE=320`，服务器带较多选项的长 OFFER 可能被 `recvfrom` 截断，导致关键选项解析失败。
- 改动位置：`Core/Src/netcfg.c`（`dhcp_build`、`netcfg_init`、`DHCP_PKT_SIZE`）
- 改动内容：
  1. `dhcp_build()`：`memset` 后增加 `p[10] = 0x80u`（flags 广播位）。
  2. `netcfg_init()` DHCP 分支：增加 `setSIPR(s_zero)`、`memcpy(g_cfg.ip, s_zero, 4)`、`g_cfg.status = NETCFG_ST_DHCP_BUSY`，再 `dhcp_start()`。
  3. `DHCP_PKT_SIZE` 320→548。
- 影响范围：仅固件 DHCP 客户端（`netcfg.c`）；静态模式、发现协议、上位机均无改动。修复后 DHCP DISCOVER 广播发送、上电 DHCP 初始化、长 OFFER 解析更可靠。
- 验证方式：`gcc -fsyntax-only` 对 `netcfg.c` 无 error；未上板验证 DHCP 实际获取 IP（需真实 DHCP 服务器环境抓包确认）。
- 遗留风险 / 待办：需在真实设备 + DHCP 服务器环境下抓包确认 DISCOVER 发出、OFFER 收到、REQUEST/ACK 完整 DORA 流程；若仍失败，需进一步排查 W5500 链路状态、socket 7 与 HTTP 互斥时序、`dhcp_poll` 的 socket 打开时序。
- 关联记录：80

### [82] 修复异步定向查询 REPLY 覆盖用户正在编辑的 IP 导致静态 IP 下发为 0.0.0.0
- 时间：2026-12-10（本轮对话）
- 类型：缺陷修复
- 触发来源：用户报告「改成静态 IP 后设备不改地址，重启后列表显示 0.0.0.0；子网掩码/网关/名称均能正常修改且重启生效，唯独 IP 变 0」
- 问题现象 / 需求描述：在 IP 输入框输入新 IP（如 192.168.97.x）并点「保存配置」后，设备 ACK 正常返回，但重启后设备 IP 变为 0.0.0.0；而子网掩码、网关、名称均能正常修改且重启后生效。
- 根本原因：上位机 `_show_detail()` 在异步定向查询的 REPLY 到达时，无条件用设备当前 IP 回填 `new_ip` 输入框。用户点选设备后 `_query_device()` 会发定向 DISCOVER，其 REPLY 稍后到达并覆盖用户刚输入的新 IP（回填为设备当前值 0.0.0.0 或旧 IP）；此时点「保存配置」读到的 `new_ip` 已被覆盖，导致下发的 IP 就是 0.0.0.0，设备 Flash 持久化的也是 0.0.0.0，重启后即为 0.0.0.0。SN/GW/名称因输入时机未命中该覆盖窗口而正常。
- 改动位置：`host/device_finder.py`（`__init__`、`_build_ui`、新增 `_on_param_edit`、`_show_detail`、`save_config`）
- 改动内容：
  1. `__init__` 增加 `self._editing = False`（用户是否正在手动编辑参数输入框）。
  2. `_build_ui` 给 IP/掩码/网关/名称四个输入框绑定 `<KeyPress>` → `_on_param_edit`；名称输入框由匿名 `ttk.Entry` 改为带引用 `self.name_entry`（原匿名 Entry 一行已删除，避免重复创建）。
  3. 新增 `_on_param_edit()`：置 `self._editing = True`。
  4. `_show_detail()`：`mac` 变化（切换设备）时强制回填并清 `_editing`；`_editing=True` 且未切换设备时，跳过 IP/掩码/网关/名称的回填，仅刷新通道视图。
  5. `save_config()`：发出 SET_ALL 后置 `self._editing = False`，使后续 ACK/REPLY 可正常回填设备实际状态。
- 影响范围：仅上位机 `host/device_finder.py`；固件无改动。修复后用户编辑参数期间不会被异步 REPLY 覆盖，静态 IP 可正确下发并持久化。
- 验证方式：`python -m py_compile` 退出码 0；`read_lints` 无 error（仅既有类型注解缺失 warning，非本次引入）；未上板实测（需真机点选设备后输入新 IP 保存并重启确认 IP 不再变 0）。
- 遗留风险 / 待办：`_editing` 依赖 `<KeyPress>` 事件置位，粘贴（鼠标右键/快捷键）若未触发 KeyPress 可能漏置位，需实测确认；建议后续对 `<FocusIn>`/剪贴板粘贴路径一并置位。
- 关联记录：75、79

### [83] 修复设备 IP 显示为 0.0.0.0 的真正根因：通道解析循环复用 ip_b 变量覆盖设备 IP
- 时间：2026-12-10（本轮对话）
- 类型：缺陷修复
- 触发来源：用户报告列表 IP 始终 0.0.0.0，经固件串口诊断 `DBG before/after` 均显示 `mode=0 ip=192.168.97.138`，确认固件 `g_cfg.ip` 正确，问题在上位机显示环节
- 问题现象 / 需求描述：上位机设备列表 IP 列始终显示 `0.0.0.0`，而固件串口诊断打印 `DBG before: mode=0 ip=192.168.97.138`、`DBG after : mode=0 ip=192.168.97.138`，证明固件网络参数（静态模式、IP=192.168.97.138）完全正确。
- 根本原因：`host/device_finder.py` 的 `_on_reply()` 中，第 530 行用 `ip_b` 解包设备 IP（`REPLY_FMT` 的 32s 之后 4s），随后在第 548 行的通道解析循环里又把 `ip_b` 复用为「每通道 remote_ip」（`CH_ENTRY_FMT` 的 `mode/port/ip/rport/en` 中第 3 个 4s），覆盖了设备 IP。第 560 行 `'ip': socket.inet_ntoa(ip_b)` 读取的是被覆盖后的值——即最后一个通道的 `remote_ip`（UDP Server 默认 `0.0.0.0`），导致列表 IP 恒为 0.0.0.0。此缺陷由记录 77（协议升 v3、REPLY 上报通道扩展段）在 `_on_reply` 新增通道解析循环时引入，复用了既有 `ip_b` 变量名。SN/GW 用 `sn_b`/`gw_b`（未被通道循环覆盖）故显示正常，与现象吻合。
- 改动位置：`host/device_finder.py`（`_on_reply` 通道解析循环，第 548/554 行）
- 改动内容：通道循环内解包变量由 `ip_b` 改为独立局部变量 `ch_rip`，避免覆盖设备 IP：
  - 修改前：`mode, port, ip_b, rport, en = struct.unpack(CH_ENTRY_FMT, ...)`；`'remote_ip': socket.inet_ntoa(ip_b)`
  - 修改后：`mode, port, ch_rip, rport, en = struct.unpack(CH_ENTRY_FMT, ...)`；`'remote_ip': socket.inet_ntoa(ch_rip)`
  - 第 560 行 `'ip': socket.inet_ntoa(ip_b)` 保持读取 REPLY 头解包出的设备 IP，不再受通道循环影响。
- 影响范围：仅上位机 `host/device_finder.py` 的 `_on_reply()`；固件无改动。修复后列表 IP 正确显示设备实际 IP，通道 `remote_ip` 仍正确解析到各自通道。局部变量 `ch_rip` 与实例属性 `self.ch_rip`（通道编辑区 StringVar）同名但作用域不同，无冲突。
- 验证方式：`python -m py_compile` 退出码 0；结合固件串口诊断（DBG 显示 ip=192.168.97.138）推断上位机此前显示 0.0.0.0 即为 `ip_b` 被覆盖所致；未上板实测（需重新运行上位机确认列表 IP 显示 192.168.97.138）。
- 遗留风险 / 待办：需真机重新运行上位机验证列表 IP 恢复正常；建议后续对 `_on_reply` 内通道解析改用一次性命名或独立作用域，避免同类变量复用隐患。
- 关联记录：77、82

### [84] 临时诊断代码添加与清理（上电强设 IP + 串口打印，定位 IP 显示 0.0.0.0）
- 时间：2026-12-10（本轮对话）
- 类型：记录修正
- 触发来源：为隔离「IP 显示 0.0.0.0」是固件问题还是上位机问题，临时在固件上电流程加诊断代码
- 问题现象 / 需求描述：需要确认固件 `netcfg_apply`/`g_cfg.ip` 上电后实际值，以判定问题归属。
- 根本原因：诊断需要。临时在 `main.c` 的 `discovery_init()` 后插入「上电强制 `netcfg_apply(静态, 192.168.97.138)` + `devcfg_save()`」，并用 `HAL_UART_Transmit` 在 USART1(115200) 打印 `netcfg_get()` 的 mode/ip。
- 改动位置：`Core/Src/main.c`（`discovery_init()` 之后临时块；`#include <stdio.h>` 临时加入）
- 改动内容：临时新增（后已整体删除，main.c 恢复原状）：上电强设 IP 与 `DBG before/after` 串口打印；`<stdio.h>` 供 `snprintf` 使用。诊断结论：串口打印 `DBG before: mode=0 ip=192.168.97.138`、`DBG after : mode=0 ip=192.168.97.138`，证明固件网络参数正确，问题在上位机显示（见记录 83）。随后删除临时块与 `<stdio.h>`，main.c 无残留（`grep` 临时测试/DBG/snprintf/t_ip 无匹配，`gcc -fsyntax-only` 无 error）。
- 影响范围：`Core/Src/main.c` 最终无净改动（临时加又删）；固件功能不变。
- 验证方式：`gcc -fsyntax-only` 无 error；`grep` 确认 `main.c` 无 `临时测试`/`DBG`/`snprintf`/`t_ip` 残留。
- 遗留风险 / 待办：无
- 关联记录：83

### [85] 第四层（netch）文件规整到 ioLibrary/NetCh 目录
- 时间：2026-12-10（本轮对话）
- 类型：重构优化
- 触发来源：用户需求「将网络中的第四层的文件全部规整到一个文件夹位置，放在 ioLibrary 的文件夹中，在里面创建一个第四层的文件夹，把相关的文件都存放在这个文件夹中」
- 问题现象 / 需求描述：第四层网络通道（netch）的源文件 `netch.c`、头文件 `netch.h`、设计文档 `net_channel_design.md` 分散在 `Core/Src`、`Core/Inc`、`Core/docs` 三处，与 ioLibrary 其它网络层（Ethernet）不在一起，不利于集中管理。
- 根本原因：第四层文件创建时未归入 ioLibrary 目录，沿用 `Core/Src`/`Core/Inc` 的通用位置。
- 改动位置：
  - `Core/Src/netch.c` → `Core/ioLibrary/NetCh/netch.c`
  - `Core/Inc/netch.h` → `Core/ioLibrary/NetCh/netch.h`
  - `Core/docs/net_channel_design.md` → `Core/ioLibrary/NetCh/net_channel_design.md`（`git mv` 保留历史）
  - `MDK-ARM/NET_test.uvprojx`（netch.c 编译条目路径、include 路径）
- 改动内容：
  - 新建 `Core/ioLibrary/NetCh/` 目录，移入 netch.c、netch.h、net_channel_design.md 三个文件。
  - `NET_test.uvprojx`：netch.c 的 `FilePath` `../Core/Src/netch.c` → `../Core/ioLibrary/NetCh/netch.c`；include 路径在 `../Core/ioLibrary/Ethernet/W5500` 之后新增 `../Core/ioLibrary/NetCh`，使 `#include "netch.h"` 仍可被 main.c/discovery.c 找到，无需改各文件的 include 语句。
  - `net_socket.h`（socket 统一分配表，被 discovery/http_server/netcfg/netch 多模块引用）保持留在 `Core/Inc`，不随第四层移动。
- 影响范围：第四层 netch 模块的物理位置；`netch.h` 的 include 依赖 main.c、discovery.c（通过 Keil include 路径解析，语句未改）；Keil 工程编译条目与 include 路径。`net_socket.h` 及引用它的模块不变。
- 验证方式：`gcc -fsyntax-only` 对 `main.c`/`discovery.c`/`devcfg.c`/`ioLibrary/NetCh/netch.c` 均 error 数 0（带 `-IioLibrary/NetCh`）；`git mv` 后确认 NetCh 目录含 3 文件，原位置已空；`grep` 确认除 WORKLOG 历史记录外无代码/配置引用旧路径。
- 遗留风险 / 待办：需在 Keil 中重新编译下载验证 netch 层功能不受影响；WORKLOG 历史记录中的旧路径（`Core/Src/netch.c` 等）为历史快照，按规则不回改。
- 关联记录：61、62、65、68、71

### [86] devcfg 默认配置宏化：设备名与通道默认值集中为宏定义
- 时间：2026-12-10（本轮对话）
- 类型：重构优化
- 触发来源：用户需求「flash 中没有配置的情况下，做一个默认的选项，保存在宏定义中；之前有配置宏定义的文件就放在那里，没有对应文件就创建一个专门管理配置的文件」
- 问题现象 / 需求描述：Flash 无有效配置（未写入/校验失败）时的默认值中，网络参数（IP/掩码/网关/DNS）已是 `w5500_port.h` 的 `NET_*_ADDR` 宏，但设备名与默认通道（CH3/CH4 的模式/端口/使能）仍硬编码在 `devcfg_default()` 函数体内，不利于统一修改。
- 根本原因：默认设备名、默认通道参数创建时未抽成宏，散落在函数体中。
- 改动位置：`Core/Src/devcfg.c`（顶部默认配置宏区、`devcfg_default()` 函数体）
- 改动内容：
  - 顶部新增「默认配置宏」区：`DEVCFG_DEF_NAME_LEN=23`、`DEVCFG_DEF_NAME="STM32F103-W5500-WebFont"`、`DEVCFG_DEF_CH3_MODE/PORT/ENABLE`、`DEVCFG_DEF_CH4_MODE/PORT/ENABLE`。
  - `devcfg_default()` 内 `memcpy(cfg->name, "STM32F103-W5500-WebFont", 23)` → `memcpy(cfg->name, DEVCFG_DEF_NAME, DEVCFG_DEF_NAME_LEN)`；CH3/CH4 的 mode/port/enable 改为引用 `DEVCFG_DEF_CH3_*`/`DEVCFG_DEF_CH4_*`。
  - 网络参数宏沿用 `w5500_port.h` 的 `NET_IP_ADDR`/`NET_MASK_ADDR`/`NET_GW_ADDR`/`NET_DNS_ADDR`（已有配置宏文件，不新建）。
- 影响范围：仅 `Core/Src/devcfg.c`；默认配置取值不变（功能等价重构）。修改默认设备名/通道参数只需改顶部宏区。
- 验证方式：`gcc -fsyntax-only` 对 `devcfg.c` error 数 0。
- 遗留风险 / 待办：无
- 关联记录：51

---

### [87] 修复 netch 通道 proto 字段未赋值导致 UDP 判断恒为假的隐患
- 时间：2026-12-10（本轮对话）
- 类型：缺陷修复
- 触发来源：可移植性分析中发现的关联问题（`netch_chan_t.proto` 字段疑似从未赋值却被读取）
- 问题现象 / 需求描述：`netch_chan_t` 结构体含独立字段 `proto`，但全代码库无任何赋值点；而 `netch_rx_ready()`（原第 228 行）与 `netch_tx_set_peer()`（原第 362 行）读取 `c->proto == Sn_MR_UDP` 做 UDP 判断。因字段恒为 0 且 `Sn_MR_UDP == 0x02`，判断恒为假，导致：UDP 通道的「伪头解析」分支（`netch_rx_ready`）与「设置发送目标」分支（`netch_tx_set_peer`）永远不进入，透传时对端地址解析失效。
- 根本原因：冗余字段 `proto` 与配置字段 `cfg.proto` 并存，代码只维护了 `cfg.proto` 却读 `proto`，字段失配。
- 改动位置：`Core/ioLibrary/NetCh/netch.c`（结构体定义、`netch_rx_ready`、`netch_tx_set_peer`）
- 改动内容：
  - `netch_chan_t` 删除冗余字段 `uint8_t proto;`（原第 39 行）。
  - `netch_rx_ready`：`if ((c->proto == Sn_MR_UDP) && (rsr >= 8u))` → `if ((c->cfg.proto == Sn_MR_UDP) && (rsr >= 8u))`。
  - `netch_tx_set_peer`：`(c->proto != Sn_MR_UDP)` → `(c->cfg.proto != Sn_MR_UDP)`。
- 影响范围：`Core/ioLibrary/NetCh/netch.c`；UDP 通道的接收伪头解析与透传目标设置恢复正常，TCP 通道行为不变（`cfg.proto` 恒为 `Sn_MR_TCP`）。
- 验证方式：`gcc -fsyntax-only`（`-DSTM32F103xB -DUSE_HAL_DRIVER`）对 `netch.c` 编译 error 数 0；grep 确认 `proto` 字段无残留引用、所有读取均指向 `cfg.proto`。未上板实测（需 Keil 重新编译下载验证 UDP 透传对端地址）。
- 遗留风险 / 待办：UDP 伪头解析与透传目标设置行为需上板回归验证；此前因字段失配，UDP 透传实际从未走对端地址分支，修复后行为可能变化。
- 关联记录：无

---

### [88] netch 模块瘦身：删除未使用的 API 与冗余字段
- 时间：2026-12-10（本轮对话）
- 类型：重构优化
- 触发来源：用户需求「对代码瘦身，把没有使用的部分清除」
- 问题现象 / 需求描述：`netch.c`/`netch.h` 中存在多个无任何调用方的公开 API 与冗余定义，增加维护负担。
- 根本原因：历史迭代遗留的未接线接口。
- 改动位置：`Core/ioLibrary/NetCh/netch.c`、`Core/ioLibrary/NetCh/netch.h`
- 改动内容（删除项，均经全库 grep 确认无调用方）：
  - `netch_switch()`（netch.c + netch.h 声明）——无调用方。
  - `netch_rx_getc()`（netch.c + netch.h 声明）——无调用方。
  - `netch_stat()`（netch.c 函数体 + netch.h 声明）——无调用方。
  - `netch_stat_t` 结构体定义（netch.h）——仅被已删除的 `netch_stat` 使用。
  - `NETCH_BRIDGE_PORT_A` / `NETCH_BRIDGE_PORT_B` 宏（netch.h）——透传端口实际来自 devcfg，无引用。
  - `netch_chan_t.proto` 字段（见记录 87，一并删除）。
  - 头部注释同步：删除「冗余切换」相关过时表述。
- 影响范围：仅 `netch` 模块内部；被删除符号均无跨模块引用，对外接口（`netch_init/open/close/failover/poll`、`rx_ready/rx_count/rx_read`、`tx_free/write/flush/done/set_peer`、`bridge_start/bridge_poll`）保持不变。`netch.c` 由 519 行减至 470 行。
- 验证方式：全库 grep 确认删除符号无调用方；`gcc -fsyntax-only`（`-DSTM32F103xB -DUSE_HAL_DRIVER`）对 `netch.c` 编译 error 数 0，无新增 warning。
- 遗留风险 / 待办：无
- 关联记录：87

---

### [89] 上位机 device_finder.py 用 PyInstaller 打包为单文件 exe 并上传 GitHub
- 时间：2026-12-11 11:57（本轮对话）
- 类型：功能新增
- 触发来源：用户需求「python 打包一个 exe 的文件，上传 github」
- 问题现象 / 需求描述：`host/device_finder.py` 为 tkinter GUI 上位机，需分发免安装可执行文件，并纳入 GitHub 版本库。
- 根本原因：无（新增交付形态）。
- 改动位置：`find_dev/host/dist/DeviceFinder.exe`（新增）、`find_dev/host/DeviceFinder.spec`（PyInstaller 自动生成）、`find_dev/Core/WORKLOG.md`
- 改动内容：
  - 打包前 `python -m py_compile device_finder.py` 校验通过；grep 确认脚本仅依赖标准库（`queue/random/socket/struct/threading/time/tkinter`），无外部资源文件读取，单文件打包无资源缺失风险。
  - 执行 `python -m PyInstaller --onefile --windowed --name DeviceFinder --distpath dist --workpath build --specpath . device_finder.py`，退出码 0，产出 `dist/DeviceFinder.exe` 约 11 MB。
  - `git add find_dev/host/dist/DeviceFinder.exe` 后以 `git commit -- <path>` 精确提交（提交 `981fd77`），不波及其它未暂存改动。
  - `git push origin master` 成功：`74136a1..981fd77 master -> master`。
- 影响范围：新增一个二进制分发产物；源码 `device_finder.py` 未修改，运行逻辑不变。
- 验证方式：PyInstaller 构建日志 `Build complete!`、退出码 0；`git status -sb` 显示 `## master...origin/master` 无 ahead/behind；`git ls-files find_dev/host/dist/` 确认 exe 已跟踪。
- 遗留风险 / 待办：exe 未在干净环境双击实测启动（仅完成构建与语法校验）；11 MB 二进制已进入 git 历史，后续版本更新会持续增大仓库体积，如需控制体积可改用 Releases 附件分发。
- 关联记录：90

---

### [90] .gitignore 排除 PyInstaller 中间产物 build/ 目录
- 时间：2026-12-11 11:57（本轮对话）
- 类型：配置调整
- 触发来源：打包过程产生 `find_dev/host/build/`（14 MB 中间产物），需防止误提交
- 问题现象 / 需求描述：PyInstaller 在 `host/build/` 生成约 14 MB 临时文件，若整体 `git add host/` 会连带提交，污染仓库。
- 根本原因：原 `.gitignore` 仅覆盖 Keil 产物与 `__pycache__`，未覆盖 PyInstaller 工作目录。
- 改动位置：`NET_test/.gitignore`（仓库根，新增第 51-52 行）
- 改动内容：追加段落「# ---- PyInstaller 打包中间产物（仅提交最终 dist/*.exe）----」及规则 `find_dev/host/build/`。
- 影响范围：仅影响 git 忽略行为；`find_dev/host/dist/` 未被忽略，exe 仍可正常提交。
- 验证方式：`git check-ignore -v host/build/` 命中 `.gitignore:52`；`git check-ignore -v host/dist/DeviceFinder.exe` 未命中（确认 exe 不被误忽略）。
- 遗留风险 / 待办：无
- 关联记录：89

---

## 变更汇总表

| 序号 | 类型 | 一句话摘要 | 文件 | 状态 |
|---|---|---|---|---|
| 1 | 依赖变更 | 复制 WIZnet ioLibrary W5500 驱动 | `Core/ioLibrary/Ethernet/*` | 已完成 |
| 2 | 功能新增 | W5500 移植层，静态 IP 192.168.97.138 | `Core/Inc/w5500_port.h`, `Core/Src/w5500_port.c` | 已完成 |
| 3 | 功能新增 | HTTP 测试页服务（80 端口） | `Core/Inc/http_server.h`, `Core/Src/http_server.c` | 已完成 |
| 4 | 配置调整 | main 接入初始化与轮询 | `Core/Src/main.c` | 已完成 |
| 5 | 配置调整 | INT 改 EXTI0 下降沿并加 ISR | `Core/Src/gpio.c`, `Core/Src/stm32f1xx_it.c` | 已完成 |
| 6 | 配置调整 | Keil 工程加分组与头文件路径 | `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 7 | 依赖变更 | 复制字库源码，CS 改 F2_CS，保留硬件 SPI 兼容开关 | `Core/Src/Fontlib.c`, `Core/Inc/Fontlib.h`, `Core/Inc/word_stock.h` | 已完成 |
| 8 | 功能新增 | 两片 Flash 共用的软件 SPI 底层与互斥片选 | `Core/Inc/flash_spi.h`, `Core/Src/flash_spi.c` | 已完成 |
| 9 | 缺陷修复 | 上电时释放两片 Flash 片选 | `Core/Src/gpio.c`, `Core/Src/main.c` | 已完成 |
| 10 | 功能新增 | 汉字输入、字模 JSON 接口与黑白方格渲染 | `Core/Src/http_server.c` | 已完成 |
| 11 | 配置调整 | Keil 新增 Font/Flash 分组 | `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 12 | 缺陷修复 | 字库首次读取预热 | `Core/Src/main.c` | 已完成 |
| 13 | 配置调整 | 新增工作日志文件并落盘历史记录 | `Core/WORKLOG.md` | 已完成 |
| 14 | 缺陷修复 | 修复分块发送遇 SOCK_BUSY 提前退出导致网页白屏 | `Core/Src/http_server.c` | 已完成 |
| 15 | 缺陷修复 | 字库请求失败增加前端诊断信息 | `Core/Src/http_server.c` | 已完成 |
| 16 | 缺陷修复 | 修复字库 JSON 缺失闭合大括号导致前端解析失败 | `Core/Src/http_server.c` | 已完成 |
| 17 | 缺陷修复 | 修复汉字字形转置（行/列优先取位颠倒） | `Core/Src/http_server.c` | 已完成 |
| 18 | 记录修正 | 更正记录 10/16 中"列优先"的误判 | `Core/WORKLOG.md` | 已完成 |
| 19 | 配置调整 | 新增 .gitignore 排除 Keil 编译产物 | `.gitignore` | 已完成 |
| 20 | 配置调整 | 新增 README.md 作为基础工程说明 | `README.md` | 已完成 |
| 21 | 配置调整 | 工程根目录初始化 Git 仓库 | `.git/` | 已完成 |
| 22 | 配置调整 | 配置 GitHub 远端并暂存全部工程文件 | `.git/config`、暂存区 | 已完成 |
| 23 | 配置调整 | 创建基础版本初始提交 `6f1707d` | Git 提交历史 | 已完成 |
| 24 | 配置调整 | 推送 master 分支到 GitHub 并建立跟踪 | GitHub 远端仓库 | 已完成 |
| 25 | 配置调整 | 补提交工作日志 22-24 使本地与远端同步 | `Core/WORKLOG.md`、Git 提交历史 | 已完成 |
| 26 | 重构优化 | 将基础工程本体移入 base/ 目录分层 | `base/`、`.gitignore`、`README.md` | 已完成 |
| 27 | 配置调整 | 提交并推送 base/ 目录重构到 GitHub | Git 提交历史、GitHub 远端仓库 | 已完成 |
| 28 | 配置调整 | 提交并推送 find_dev 开发版本备份到 GitHub | Git 提交历史、GitHub 远端仓库、`find_dev/Core/WORKLOG.md`、`.gitignore` | 已完成 |
| 29 | 功能新增 | 新增 UDP 设备发现上位机与局域网设备列表 | `find_dev/host/device_finder.py` | 已完成 |
| 30 | 功能新增 | 固件实现 UDP 发现监听与 REPLY 应答 | `find_dev/Core/Inc/discovery.h`, `find_dev/Core/Src/discovery.c`, `main.c`, `NET_test.uvprojx` | 已完成 |
| 31 | 功能新增 | 新增 LED 三态诊断指示定位发现链路 | `find_dev/Core/Src/discovery.c`, `main.c` | 已完成 |
| 32 | 缺陷修复 | 修复多网卡环境下 UDP 广播走错网卡 | `find_dev/host/device_finder.py` | 已完成 |
| 33 | 功能新增 | 增加通过 UDP 配置设备 IP 地址的功能 | `device_finder.py`, `discovery.c` | 已完成 |
| 34 | 功能新增 | 上位机重构为左右分栏，增加设备详情与配置项预留 | `find_dev/host/device_finder.py` | 已完成 |
| 35 | 功能新增 | 广播地址改回有限广播并增加网卡选择 | `find_dev/host/device_finder.py` | 已完成 |
| 36 | 缺陷修复 | 修复改 IP 后再次配置失效：SET 改广播下发并即时同步 | `find_dev/host/device_finder.py` | 已完成 |
| 37 | 功能新增 | 固件统一网络配置模块与轻量 DHCP 客户端 | `Core/Inc/netcfg.h`, `Core/Src/netcfg.c`, `Core/Src/main.c` | 已完成 |
| 38 | 功能新增 | REPLY 回报掩码/网关/DHCP，SET 携带完整网络参数 | `Core/Src/discovery.c`, `Core/Inc/discovery.h` | 已完成 |
| 39 | 功能新增 | 上位机增加掩码/网关/DHCP 配置并同步显示 | `find_dev/host/device_finder.py` | 已完成 |
| 40 | 缺陷修复 | HTTP 页面与 JSON 接口改为读取当前网络参数 | `Core/Src/http_server.c` | 已完成 |
| 41 | 配置调整 | Keil 工程加入 netcfg.c | `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 42 | 缺陷修复 | 设备列表改为常驻，不再按超时自动消失 | `find_dev/host/device_finder.py` | 已完成 |
| 43 | 功能新增 | 固件协议 v2：CRC16 校验与全广播应答 | `Core/Src/discovery.c` | 已完成 |
| 44 | 功能新增 | 上位机协议 v2：CRC16、固定端口、随机 session | `find_dev/host/device_finder.py` | 已完成 |
| 45 | 功能新增 | 固件新增设置设备名称消息（GBK / 限长 32B） | `Core/Src/discovery.c` | 已完成 |
| 46 | 功能新增 | 上位机增加设备名称编辑与 GBK 限长 | `find_dev/host/device_finder.py` | 已完成 |
| 47 | 重构优化 | 删除上位机重复的设备详情区 | `find_dev/host/device_finder.py` | 已完成 |
| 48 | 配置调整 | 归档 find_dev 开发进度（记录 29-47） | `Core/WORKLOG.md`、Git 提交历史 | 已完成 |
| 49 | 功能新增 | 固件新增 SET_ALL 合并配置消息 | `Core/Src/discovery.c` | 已完成 |
| 50 | 重构优化 | 上位机合并为单一「保存配置」按钮 | `find_dev/host/device_finder.py` | 已完成 |
| 51 | 功能新增 | 新增 devcfg 配置持久化模块（Flash 最后一页 + UID 唯一 MAC） | `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `main.c`, `w5500_port.c`, `netcfg.c`, `discovery.c` | 已完成 |
| 52 | 缺陷修复 | 修复 devcfg CRC 覆盖范围缺陷（sizeof-2 → offsetof） | `Core/Src/devcfg.c` | 已完成 |
| 53 | 功能新增 | 配置下发成功后写 Flash 并同步持久化缓存 | `Core/Src/netcfg.c`, `Core/Src/discovery.c` | 已完成 |
| 54 | 配置调整 | Keil 工程加入 devcfg.c 并显式包含 flash_ex 头文件 | `MDK-ARM/NET_test.uvprojx`, `Core/Src/devcfg.c` | 已完成 |
| 55 | 重构优化 | 交换 socket 分配并新增统一分配头文件 | `Core/Inc/net_socket.h`, `discovery.c`, `http_server.c`, `netcfg.c` | 已完成 |
| 56 | 重构优化 | 发现模块分层重构：参数结构 + 帧层 + 消息注册表 | `Core/Src/discovery.c`, `Core/Inc/discovery.h` | 已完成 |
| 57 | 重构优化 | 提升可移植性：LED 可裁剪与遗留 MAC 宏清理 | `Core/Src/discovery.c`, `Core/Inc/w5500_port.h` | 已完成 |
| 58 | 配置调整 | 归档当前进度到 Git 并补充 Python 缓存忽略规则 | `.gitignore`, `Core/WORKLOG.md`, Git 提交历史 | 已完成 |
| 59 | 配置调整 | 新增第四层网络通道管理设计文档（草案） | `Core/docs/net_channel_design.md` | 已完成 |
| 60 | 配置调整 | 备份第四层设计草案与 Keil 工程状态到 Git（6b8e42f） | Git 提交历史 | 已完成 |
| 61 | 功能新增 | 实现第四层网络通道管理代码框架（netch） | `Core/Inc/netch.h`, `Core/Src/netch.c`, `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 62 | 功能新增 | 新增两个通道的双向 UDP 透传 | `Core/Inc/netch.h`, `Core/Src/netch.c`, `Core/Src/main.c` | 已完成 |
| 63 | 功能新增 | 上位机新增通道配置文件与配置界面 | `host/device_finder.py`, `host/channels.json` | 已完成 |
| 64 | 缺陷修复 | 修复上位机通道配置的静态类型检查错误 | `host/device_finder.py` | 已完成 |
| 65 | 重构优化 | 通道 1~6 与 socket 1~6 一一对应，移除服务通道与冗余轮换 | `Core/Inc/netch.h`, `Core/Src/netch.c` | 已完成 |
| 66 | 功能新增 | sock7 服务复用：DHCP 优先、HTTP 避让 | `Core/Inc/net_socket.h`, `Core/Inc/netcfg.h`, `Core/Src/netcfg.c`, `Core/Src/http_server.c` | 已完成 |
| 67 | 重构优化 | 上位机通道配置改为 6 通道 CH1~CH6 | `host/device_finder.py`, `host/channels.json` | 已完成 |
| 68 | 功能新增 | 固件 netch 增加 TCP/UDP 客户端与服务端角色配置 | `Core/Inc/netch.h`, `Core/Src/netch.c` | 已完成 |
| 69 | 功能新增 | 上位机通道配置增加角色与远端地址 | `host/device_finder.py`, `host/channels.json` | 已完成 |
| 70 | 重构优化 | 调整上位机界面比例，通道配置完整显示 | `host/device_finder.py` | 已完成 |
| 71 | 缺陷修复 | 修复 TCP 通道无法建立连接的状态机缺陷 | `Core/Src/netch.c` | 已完成 |
| 72 | 功能新增 | 实现通道配置下发协议 SET_CH 与 Flash 持久化 | `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `Core/Src/discovery.c`, `Core/Src/main.c`, `host/device_finder.py` | 已完成 |
| 73 | 重构优化 | 上位机布局改为 place 自由模式并建立坐标参考文档 | `host/device_finder.py`, `host/UI_LAYOUT.md` | 已完成 |
| 74 | 重构优化 | 设备列表精简展示列并统一 session/seq 自增 | `host/device_finder.py` | 已完成 |
| 75 | 功能新增 | 选中设备时定向查询并回填最新配置 | `host/device_finder.py` | 已完成 |
| 76 | 重构优化 | 通道配置重构为单一 mode 字段并精简界面 | `host/device_finder.py`, `host/channels.json`, `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `Core/Src/discovery.c`, `Core/Src/main.c` | 已完成 |
| 77 | 功能新增 | 协议升 v3：REPLY 上报通道数，通道区跟随选中设备 | `host/device_finder.py`, `Core/Src/discovery.c` | 已完成 |
| 78 | 缺陷修复 | 取消自动轮询广播并修复保存配置按钮显示 | `host/device_finder.py` | 已完成 |
| 79 | 缺陷修复 | 修复点选设备后反复定向查询导致界面卡死 | `host/device_finder.py` | 已完成 |
| 80 | 功能新增 | 选择 DHCP 时禁用 IP/掩码/网关输入框 | `host/device_finder.py` | 已完成 |
| 81 | 缺陷修复 | 修复 DHCP 客户端获取不到 IP 的三处缺陷 | `Core/Src/netcfg.c` | 已完成 |
| 82 | 缺陷修复 | 修复异步 REPLY 覆盖用户编辑的 IP 导致静态 IP 下发为 0 | `host/device_finder.py` | 已完成 |
| 83 | 缺陷修复 | 修复通道解析循环复用 ip_b 覆盖设备 IP 导致列表显示 0.0.0.0 | `host/device_finder.py` | 已完成 |
| 84 | 记录修正 | 临时诊断代码添加与清理（上电强设 IP + 串口打印） | `Core/Src/main.c` | 已完成 |
| 85 | 重构优化 | 第四层 netch 文件规整到 ioLibrary/NetCh 目录 | `Core/ioLibrary/NetCh/*`, `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 86 | 重构优化 | devcfg 默认配置宏化（设备名与通道默认值集中为宏） | `Core/Src/devcfg.c` | 已完成 |
| 87 | 缺陷修复 | 修复 netch 通道 proto 字段未赋值导致 UDP 判断恒为假 | `Core/ioLibrary/NetCh/netch.c` | 已完成 |
| 88 | 重构优化 | netch 模块瘦身，删除未使用的 switch/rx_getc/stat/端口宏等 | `Core/ioLibrary/NetCh/netch.c`, `Core/ioLibrary/NetCh/netch.h` | 已完成 |
| 89 | 功能新增 | 上位机打包单文件 DeviceFinder.exe 并推送 GitHub | `find_dev/host/dist/DeviceFinder.exe`, `find_dev/host/DeviceFinder.spec` | 已完成 |
| 90 | 配置调整 | .gitignore 排除 PyInstaller 中间产物 build/ | `NET_test/.gitignore` | 已完成 |

## 当前累计改动清单

| 序号 | 类型 | 一句话摘要 | 文件 | 状态 |
|---|---|---|---|---|
| 1 | 依赖变更 | 复制 WIZnet ioLibrary W5500 驱动 | `Core/ioLibrary/Ethernet/*` | 已完成 |
| 2 | 功能新增 | W5500 移植层，静态 IP 192.168.97.138 | `Core/Inc/w5500_port.h`, `Core/Src/w5500_port.c` | 已完成 |
| 3 | 功能新增 | HTTP 测试页服务（80 端口） | `Core/Inc/http_server.h`, `Core/Src/http_server.c` | 已完成 |
| 4 | 配置调整 | main 接入初始化与轮询 | `Core/Src/main.c` | 已完成 |
| 5 | 配置调整 | INT 改 EXTI0 下降沿并加 ISR | `Core/Src/gpio.c`, `Core/Src/stm32f1xx_it.c` | 已完成 |
| 6 | 配置调整 | Keil 工程加分组与头文件路径 | `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 7 | 依赖变更 | 复制字库源码，CS 改 F2_CS，保留硬件 SPI 兼容开关 | `Core/Src/Fontlib.c`, `Core/Inc/Fontlib.h`, `Core/Inc/word_stock.h` | 已完成 |
| 8 | 功能新增 | 两片 Flash 共用的软件 SPI 底层与互斥片选 | `Core/Inc/flash_spi.h`, `Core/Src/flash_spi.c` | 已完成 |
| 9 | 缺陷修复 | 上电时释放两片 Flash 片选 | `Core/Src/gpio.c`, `Core/Src/main.c` | 已完成 |
| 10 | 功能新增 | 汉字输入、字模 JSON 接口与黑白方格渲染 | `Core/Src/http_server.c` | 已完成 |
| 11 | 配置调整 | Keil 新增 Font/Flash 分组 | `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 12 | 缺陷修复 | 字库首次读取预热 | `Core/Src/main.c` | 已完成 |
| 13 | 配置调整 | 新增工作日志文件并落盘历史记录 | `Core/WORKLOG.md` | 已完成 |
| 14 | 缺陷修复 | 修复分块发送遇 SOCK_BUSY 提前退出导致网页白屏 | `Core/Src/http_server.c` | 已完成 |
| 15 | 缺陷修复 | 字库请求失败增加前端诊断信息 | `Core/Src/http_server.c` | 已完成 |
| 16 | 缺陷修复 | 修复字库 JSON 缺失闭合大括号导致前端解析失败 | `Core/Src/http_server.c` | 已完成 |
| 17 | 缺陷修复 | 修复汉字字形转置（行/列优先取位颠倒） | `Core/Src/http_server.c` | 已完成 |
| 18 | 记录修正 | 更正记录 10/16 中"列优先"的误判 | `Core/WORKLOG.md` | 已完成 |
| 19 | 配置调整 | 新增 .gitignore 排除 Keil 编译产物 | `.gitignore` | 已完成 |
| 20 | 配置调整 | 新增 README.md 作为基础工程说明 | `README.md` | 已完成 |
| 21 | 配置调整 | 工程根目录初始化 Git 仓库 | `.git/` | 已完成 |
| 22 | 配置调整 | 配置 GitHub 远端并暂存全部工程文件 | `.git/config`、暂存区 | 已完成 |
| 23 | 配置调整 | 创建基础版本初始提交 `6f1707d` | Git 提交历史 | 已完成 |
| 24 | 配置调整 | 推送 master 分支到 GitHub 并建立跟踪 | GitHub 远端仓库 | 已完成 |
| 25 | 配置调整 | 补提交工作日志 22-24 使本地与远端同步 | `Core/WORKLOG.md`、Git 提交历史 | 已完成 |
| 26 | 重构优化 | 将基础工程本体移入 base/ 目录分层 | `base/`、`.gitignore`、`README.md` | 已完成 |
| 27 | 配置调整 | 提交并推送 base/ 目录重构到 GitHub | Git 提交历史、GitHub 远端仓库 | 已完成 |
| 28 | 配置调整 | 提交并推送 find_dev 开发版本备份到 GitHub | Git 提交历史、GitHub 远端仓库、`find_dev/Core/WORKLOG.md`、`.gitignore` | 已完成 |

| 29 | 功能新增 | 新增 UDP 设备发现上位机与局域网设备列表 | `find_dev/host/device_finder.py` | 已完成 |

| 30 | 功能新增 | 固件实现 UDP 发现监听与 REPLY 应答 | `find_dev/Core/Inc/discovery.h`, `find_dev/Core/Src/discovery.c`, `main.c`, `NET_test.uvprojx` | 已完成 |

| 31 | 功能新增 | 新增 LED 三态诊断指示定位发现链路 | `find_dev/Core/Src/discovery.c`, `main.c` | 已完成 |

| 32 | 缺陷修复 | 修复多网卡环境下 UDP 广播走错网卡 | `find_dev/host/device_finder.py` | 已完成 |

| 33 | 功能新增 | 增加通过 UDP 配置设备 IP 地址的功能 | `device_finder.py`, `discovery.c` | 已完成 |

| 34 | 功能新增 | 上位机重构为左右分栏，增加设备详情与配置项预留 | `find_dev/host/device_finder.py` | 已完成 |

| 35 | 功能新增 | 广播地址改回有限广播并增加网卡选择 | `find_dev/host/device_finder.py` | 已完成 |

| 36 | 缺陷修复 | 修复改 IP 后再次配置失效：SET 改广播下发并即时同步 | `find_dev/host/device_finder.py` | 已完成 |

| 37 | 功能新增 | 固件统一网络配置模块与轻量 DHCP 客户端 | `Core/Inc/netcfg.h`, `Core/Src/netcfg.c`, `Core/Src/main.c` | 已完成 |

| 38 | 功能新增 | REPLY 回报掩码/网关/DHCP，SET 携带完整网络参数 | `Core/Src/discovery.c`, `Core/Inc/discovery.h` | 已完成 |

| 39 | 功能新增 | 上位机增加掩码/网关/DHCP 配置并同步显示 | `find_dev/host/device_finder.py` | 已完成 |

| 40 | 缺陷修复 | HTTP 页面与 JSON 接口改为读取当前网络参数 | `Core/Src/http_server.c` | 已完成 |

| 41 | 配置调整 | Keil 工程加入 netcfg.c | `MDK-ARM/NET_test.uvprojx` | 已完成 |

| 42 | 缺陷修复 | 设备列表改为常驻，不再按超时自动消失 | `find_dev/host/device_finder.py` | 已完成 |

| 43 | 功能新增 | 固件协议 v2：CRC16 校验与全广播应答 | `Core/Src/discovery.c` | 已完成 |

| 44 | 功能新增 | 上位机协议 v2：CRC16、固定端口、随机 session | `find_dev/host/device_finder.py` | 已完成 |

| 45 | 功能新增 | 固件新增设置设备名称消息（GBK / 限长 32B） | `Core/Src/discovery.c` | 已完成 |

| 46 | 功能新增 | 上位机增加设备名称编辑与 GBK 限长 | `find_dev/host/device_finder.py` | 已完成 |

| 47 | 重构优化 | 删除上位机重复的设备详情区 | `find_dev/host/device_finder.py` | 已完成 |

| 48 | 配置调整 | 归档 find_dev 开发进度（记录 29-47） | `Core/WORKLOG.md`、Git 提交历史 | 已完成 |

| 49 | 功能新增 | 固件新增 SET_ALL 合并配置消息 | `Core/Src/discovery.c` | 已完成 |

| 50 | 重构优化 | 上位机合并为单一「保存配置」按钮 | `find_dev/host/device_finder.py` | 已完成 |

| 51 | 功能新增 | 新增 devcfg 配置持久化模块（Flash 最后一页 + UID 唯一 MAC） | `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `main.c`, `w5500_port.c`, `netcfg.c`, `discovery.c` | 已完成 |

| 52 | 缺陷修复 | 修复 devcfg CRC 覆盖范围缺陷（sizeof-2 → offsetof） | `Core/Src/devcfg.c` | 已完成 |

| 53 | 功能新增 | 配置下发成功后写 Flash 并同步持久化缓存 | `Core/Src/netcfg.c`, `Core/Src/discovery.c` | 已完成 |

| 54 | 配置调整 | Keil 工程加入 devcfg.c 并显式包含 flash_ex 头文件 | `MDK-ARM/NET_test.uvprojx`, `Core/Src/devcfg.c` | 已完成 |

| 55 | 重构优化 | 交换 socket 分配并新增统一分配头文件 | `Core/Inc/net_socket.h`, `discovery.c`, `http_server.c`, `netcfg.c` | 已完成 |

| 56 | 重构优化 | 发现模块分层重构：参数结构 + 帧层 + 消息注册表 | `Core/Src/discovery.c`, `Core/Inc/discovery.h` | 已完成 |

| 57 | 重构优化 | 提升可移植性：LED 可裁剪与遗留 MAC 宏清理 | `Core/Src/discovery.c`, `Core/Inc/w5500_port.h` | 已完成 |

| 58 | 配置调整 | 归档当前进度到 Git 并补充 Python 缓存忽略规则 | `.gitignore`, `Core/WORKLOG.md`, Git 提交历史 | 已完成 |

| 59 | 配置调整 | 新增第四层网络通道管理设计文档（草案） | `Core/docs/net_channel_design.md` | 已完成 |

| 60 | 配置调整 | 备份第四层设计草案与 Keil 工程状态到 Git（6b8e42f） | Git 提交历史 | 已完成 |

| 61 | 功能新增 | 实现第四层网络通道管理代码框架（netch） | `Core/Inc/netch.h`, `Core/Src/netch.c`, `MDK-ARM/NET_test.uvprojx` | 已完成 |

| 62 | 功能新增 | 新增两个通道的双向 UDP 透传 | `Core/Inc/netch.h`, `Core/Src/netch.c`, `Core/Src/main.c` | 已完成 |

| 63 | 功能新增 | 上位机新增通道配置文件与配置界面 | `host/device_finder.py`, `host/channels.json` | 已完成 |

| 64 | 缺陷修复 | 修复上位机通道配置的静态类型检查错误 | `host/device_finder.py` | 已完成 |

| 65 | 重构优化 | 通道 1~6 与 socket 1~6 一一对应，移除服务通道与冗余轮换 | `Core/Inc/netch.h`, `Core/Src/netch.c` | 已完成 |

| 66 | 功能新增 | sock7 服务复用：DHCP 优先、HTTP 避让 | `Core/Inc/net_socket.h`, `Core/Inc/netcfg.h`, `Core/Src/netcfg.c`, `Core/Src/http_server.c` | 已完成 |

| 67 | 重构优化 | 上位机通道配置改为 6 通道 CH1~CH6 | `host/device_finder.py`, `host/channels.json` | 已完成 |

| 68 | 功能新增 | 固件 netch 增加 TCP/UDP 客户端与服务端角色配置 | `Core/Inc/netch.h`, `Core/Src/netch.c` | 已完成 |

| 69 | 功能新增 | 上位机通道配置增加角色与远端地址 | `host/device_finder.py`, `host/channels.json` | 已完成 |

| 70 | 重构优化 | 调整上位机界面比例，通道配置完整显示 | `host/device_finder.py` | 已完成 |

| 71 | 缺陷修复 | 修复 TCP 通道无法建立连接的状态机缺陷 | `Core/Src/netch.c` | 已完成 |

| 72 | 功能新增 | 实现通道配置下发协议 SET_CH 与 Flash 持久化 | `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `Core/Src/discovery.c`, `Core/Src/main.c`, `host/device_finder.py` | 已完成 |

| 73 | 重构优化 | 上位机布局改为 place 自由模式并建立坐标参考文档 | `host/device_finder.py`, `host/UI_LAYOUT.md` | 已完成 |

| 74 | 重构优化 | 设备列表精简展示列并统一 session/seq 自增 | `host/device_finder.py` | 已完成 |

| 75 | 功能新增 | 选中设备时定向查询并回填最新配置 | `host/device_finder.py` | 已完成 |

| 76 | 重构优化 | 通道配置重构为单一 mode 字段并精简界面 | `host/device_finder.py`, `host/channels.json`, `Core/Inc/devcfg.h`, `Core/Src/devcfg.c`, `Core/Src/discovery.c`, `Core/Src/main.c` | 已完成 |

| 77 | 功能新增 | 协议升 v3：REPLY 上报通道数，通道区跟随选中设备 | `host/device_finder.py`, `Core/Src/discovery.c` | 已完成 |

| 78 | 缺陷修复 | 取消自动轮询广播并修复保存配置按钮显示 | `host/device_finder.py` | 已完成 |

| 79 | 缺陷修复 | 修复点选设备后反复定向查询导致界面卡死 | `host/device_finder.py` | 已完成 |

| 80 | 功能新增 | 选择 DHCP 时禁用 IP/掩码/网关输入框 | `host/device_finder.py` | 已完成 |

| 81 | 缺陷修复 | 修复 DHCP 客户端获取不到 IP 的三处缺陷 | `Core/Src/netcfg.c` | 已完成 |
| 82 | 缺陷修复 | 修复异步 REPLY 覆盖用户编辑的 IP 导致静态 IP 下发为 0 | `host/device_finder.py` | 已完成 |
| 83 | 缺陷修复 | 修复通道解析循环复用 ip_b 覆盖设备 IP 导致列表显示 0.0.0.0 | `host/device_finder.py` | 已完成 |
| 84 | 记录修正 | 临时诊断代码添加与清理（上电强设 IP + 串口打印） | `Core/Src/main.c` | 已完成 |
| 85 | 重构优化 | 第四层 netch 文件规整到 ioLibrary/NetCh 目录 | `Core/ioLibrary/NetCh/*`, `MDK-ARM/NET_test.uvprojx` | 已完成 |
| 86 | 重构优化 | devcfg 默认配置宏化（设备名与通道默认值集中为宏） | `Core/Src/devcfg.c` | 已完成 |
| 87 | 缺陷修复 | 修复 netch 通道 proto 字段未赋值导致 UDP 判断恒为假 | `Core/ioLibrary/NetCh/netch.c` | 已完成 |
| 88 | 重构优化 | netch 模块瘦身，删除未使用的 switch/rx_getc/stat/端口宏等 | `Core/ioLibrary/NetCh/netch.c`, `Core/ioLibrary/NetCh/netch.h` | 已完成 |
| 89 | 功能新增 | 上位机打包单文件 DeviceFinder.exe 并推送 GitHub | `find_dev/host/dist/DeviceFinder.exe`, `find_dev/host/DeviceFinder.spec` | 已完成 |
| 90 | 配置调整 | .gitignore 排除 PyInstaller 中间产物 build/ | `NET_test/.gitignore` | 已完成 |
