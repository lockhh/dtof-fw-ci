#ifndef SG_CONFIG_H
#define SG_CONFIG_H

#include "gd32a50x.h"

/* 产品板 UART：USART1 PB15/PD0，Scatter: app_a.sct @ 0x08006000 */

/*
 * APP RX 方式：
 * 0 = 主循环轮询 RBNE
 * 1 = DMA 循环收（产品默认，已验证）
 */
#ifndef SG_UART_RX_USE_DMA
#define SG_UART_RX_USE_DMA              1U
#endif

/* DMA RX 环形缓冲（SG_UART_RX_USE_DMA=1 时使用）
 * 115200、10bit/字节：512B ≈ 44ms 无人 poll 才盖环（256B 约 22ms） */
#define SG_UART_RX_DMA_BUF_SIZE     512U

/* TX 长度 >= 此阈值才走 DMA（LADA 短帧轮询更快，256B 升级包走 DMA） */
#define SG_UART_DMA_TX_THRESHOLD    16U

#define SG_UART_DMA_PERIPH          DMA0
#define SG_UART_DMA_RX_CH           DMA_CH4
#define SG_UART_DMA_TX_CH           DMA_CH5
#define SG_UART_DMA_RX_REQUEST      DMA_REQUEST_USART1_RX
#define SG_UART_DMA_TX_REQUEST      DMA_REQUEST_USART1_TX

#define SG_UART_BAUD_APP            115200U   /* APP 模式 */
#define SG_UART_BAUD_BOOT           195312U    /* Boot 模式 */
#define SG_UART_BAUDRATE            SG_UART_BAUD_APP
#define SG_PROTOCOL_DEFAULT_TIMEOUT_MS  1000U
#define SG_UART_INTER_BYTE_TIMEOUT_MS   20U
#define SG_UART_IO_TIMEOUT_MS           100U
#define SG_UART_RX_BUF_SIZE         512U  /* 与 DMA 环同大，一次 poll 搬完不冲软件环 */

/* UART 链路握手：先等 NTF_MCU_READY，超时后用 READ_FW_VERSION 探测 */
#define SG_LINK_READY_WAIT_MS           2500U
#define SG_LINK_PROBE_RETRY_MS          500U
#define SG_LINK_PROBE_MAX_RETRY         5U     /* 探测最多 5 次，之后停止 */

/*
 * SPAD 启动下发方式：
 * 0 = 异步（主循环 poll + handshake_poll + apply_spad_config）——产品板异步
 * 1 = 同步（启动阶段 handshake_wait + apply_spad_config_sync）——联调保底
 * TODO(cleanup): 联调保底宏；量产保持 0，验证完可删宏及 main/#if 同步分支与 sg_api_sync。
 */
#define SG_SPAD_CFG_USE_SYNC            0U

/*
 * 联调：跳过 0x010E 测量周期。
 * 0=下发（SA100 新格式：3×uint32 period_long/short/wait）；1=跳过。
 */
#ifndef SG_SPAD_CFG_SKIP_MEAS_PERIOD
#define SG_SPAD_CFG_SKIP_MEAS_PERIOD    0U
#endif

/*
 * 精简 apply：停流(0x0134=0) → RAND_SEED(0x010D) → TH_CAL K(0x011F)
 *            → Offset(0x0120) → Fire_Mode(0x0135) → 启流(0x0134=1)。
 * 0=完整下发（再含 DSP/脉宽/shot/周期等）；1=仅上述（当前产品所需）。
 */
#ifndef SG_SPAD_CFG_SKIP_PARAM_CMDS
#define SG_SPAD_CFG_SKIP_PARAM_CMDS     1U
#endif

/*
 * 上电 apply 是否额外发 0x013B 占空比。
 * 1~99=下发该百分比；0=不上电改占空比（模组保持自身默认，I2C 0x0015 仍可事后改）。
 */
#ifndef SG_SPAD_CFG_BOOT_PWM0_DUTY
#define SG_SPAD_CFG_BOOT_PWM0_DUTY      0U
#endif

/* 上电 apply 长模式阈值滤波全 0；I2C 0x0016/0x0017 仍可事后改 */
#define SG_TH_K1_LONG_DEFAULT           0U
#define SG_TH_K2_LONG_DEFAULT           0U
#define SG_TH_OFFSET1_LONG_DEFAULT      0UL
#define SG_TH_OFFSET2_LONG_DEFAULT      0UL

/* 长距段激光 PCH（SA100 0x0144）：常用 200，上限 512；CDB 0x0029 事后改；0=长距灭光 */
#define SG_LASER_PCH_PERIOD_LONG_DEFAULT   200U
#define SG_LASER_PCH_PERIOD_LONG_MAX       512U
/* 短距段激光 PCH（SA100 0x0146）：上电默认 64，上限 160；CDB 0x0018 事后改 */
#define SG_LASER_PCH_PERIOD_SHORT_DEFAULT  64U
#define SG_LASER_PCH_PERIOD_SHORT_MAX      160U

/* 长距 shot 时序（SA100 0x0151，CDB 0x002A）。v6.34 上电默认，间隔交错到对侧激光。
 * G = pch 下降沿到对侧 laser 上升沿（ns）。脉宽 250，周期 1240，出光 123/738。
 *   pch1_wait = laser0_wait - pch_width - G          （本周期 laser0）
 *   pch0_wait = period + laser1_wait - pch_width - G （下一周期 laser1）
 * G=250 时 pch_wait 为 238 / 863，与 SG 表一致。
 * 下限 123：pch0 终点不得超过 1240。上限 359：pch1 起点不得压到 laser1 的 6 ns 出光。 */
#define SG_SHOT_PERIOD_LONG                1240U
#define SG_SHOT_LASER_WAIT_LONG0           738U
#define SG_SHOT_LASER_WAIT_LONG1           123U
#define SG_SHOT_PCH_WIDTH_LONG             250U
#define SG_SHOT_TRIG_WIDTH_LONG            6U
#define SG_SHOT_PCH_GAP_MIN                123U
#define SG_SHOT_PCH_GAP_MAX                359U

/*
 * Flash 分区（与 docs/JLink烧录写入参数汇总.xlsx / 桌面同表 一致）：
 *   0x08000000 Boot | 0x08006000 主APP | 0x08023000 拓展Boot(B区)
 *   0x08028000 SPAD固件缓存 | 0x08005800~0x05BFF OTA包头 | 0x08005000~ 产线参数
 *
 * APP 联调控制字（原 0x5520 车厂版本区已改作 SPAD 升级触发；0x552C~0x553F 打火+诊断）：
 * 擦除默认 0xFF；J-Link 写字节即可（小端写 Word 时低字节在前）。
 *
 * | 地址       | 默认 | 值 0xAA 含义 |
 * | 0x0800552C | 曾用于内外触发；现固件固定外触发，不再读此字节 |
 * | 0x0800552D | 0xFF apply 后自动启流 | 不自动启流，等 I2C 0x00→start_stop→0x0134 |
 *
 * 清用户 Flash 标志（打火位+升级诊断占用 0x552C~0x553F，故放在 SN 后）：
 * | 0x08005580 | 写 0xDDDDDDDD → 调 CMD_CLEAR_USER_FLASH_FLAG(0x0136)，成功发起后清 0 |
 *
 * LADA 告警联调落盘（SG_ALARM_QUERY_PERIODIC_ENABLE=1 时每 1s 查 0x0137；内容变化才写）：
 * | 0x08005588 | 结果：OK=0x0A0B0C0D；失败=sg_status_t |
 * | 0x0800558C | bit0~15=整帧长；bit16~23=Count；bit24~31=sg_status |
 * | 0x08005590 | 原始应答整帧：AA 09 37 | Count | Bitmap | Entry…（最长约 141B） |
 * EEPROM 镜像：0x1E00 起（magic+result+len + 整帧）
 * 故障历史环（log_alarm，位图边沿才写）：0x2000 头，数据 0x2040～0x6FFF，单条 32B
 */
#define SG_FLASH_FIRE_MODE_ADDR         0x0800552CU
#define SG_FLASH_AUTO_START_ADDR        0x0800552DU
#define SG_FLASH_FLAG_ALT               0xAAU  /* 相对默认的切换值 */
#define SG_FLASH_CLR_USER_FLAG_ADDR     0x08005580U
#define SG_FLASH_CLR_USER_FLAG_MAGIC    0xDDDDDDDDU
#define SG_FLASH_ALARM_RESULT_ADDR      0x08005588U
#define SG_FLASH_ALARM_META_ADDR        0x0800558CU
#define SG_FLASH_ALARM_DUMP_ADDR        0x08005590U
#define SG_FLASH_ALARM_DUMP_MAX         160U  /* ≥141；同页勿越过 0x08005800 */
#define SG_E2P_ALARM_DUMP_ADDR          0x1E00U
#define SG_E2P_ALARM_DUMP_MAGIC         0xA5093701U
/*
 * 告警 API 联调：1=每 SG_ALARM_QUERY_PERIOD_MS 发 0x0137 并落盘；0=量产关闭。
 * 开/关宏各编一版即可，无需 J-Link 写魔数。
 * TODO(cleanup): 量产默认改 0；验证完可删周期查询/落盘实现与 Flash 0x5588~ 区定义。
 */
#ifndef SG_ALARM_QUERY_PERIODIC_ENABLE
#define SG_ALARM_QUERY_PERIODIC_ENABLE  0U  /* 调试暂关；联调告警改回 1 */
#endif
#ifndef SG_ALARM_QUERY_PERIOD_MS
#define SG_ALARM_QUERY_PERIOD_MS        1000U
#endif

/* TM_V2 温度周期查询（0x0145）：1=约 2s 一次；0=关闭（调试 0151 等时避免抢 dispatcher） */
#ifndef SG_TM_V2_TEMP_POLL_ENABLE
#define SG_TM_V2_TEMP_POLL_ENABLE       0U  /* 调试暂关；量产/温测改回 1 */
#endif
/* TM_V2 温度查询周期；对端约 2s 采样一次 */
#define SG_TM_V2_TEMP_POLL_PERIOD_MS        2000U

/* LADA 协议 */
#define SG_LADA_FRAME_HEADER        0xAAU
#define SG_LADA_RSP_ERROR_OPCODE    0x0903U
#define SG_LADA_RSP_ERROR_LEN       7U
#define SG_LADA_FRAME_MIN_LEN       3U
/*
 * 整帧上限（含 AA+opcode）。
 * 常规交互 ≤15B；告警 0x0937 当前最大约 141B（8+19×7）。
 * 取 256 与 UART RX ring 对齐，并为后续告警扩展留余量。
 */
#define SG_LADA_FRAME_MAX_LEN       256U

/* 告警 0x0937：变长应答布局 */
#define SG_ALARM_ENTRY_SIZE             7U
#define SG_ALARM_COUNT_MAX_DOC          19U  /* 文档现行上限；解析以缓冲容量为准 */
#define SG_RSP_ALARM_STATUS_HDR_LEN     8U  /* AA+op(2)+Count(1)+Bitmap(4) */
#define SG_RSP_ALARM_STATUS_MIN_LEN     SG_RSP_ALARM_STATUS_HDR_LEN
#define SG_RSP_CLEAR_ALARM_LEN          7U  /* AA+op + bitmap(4) */
#define SG_RSP_SET_ALARM_MASK_LEN       7U  /* AA+op + mask(4) */

/* Boot 升级协议 */
/* 《固件更新协议》帧常量（对端 APP；宏名历史遗留含 BOOT，勿与 BOOT_MODE 混淆） */
#define SG_BOOT_CMD_HEADER              0x55U
#define SG_BOOT_RSP_HEADER              0xAAU
#define SG_BOOT_FRAME_LEN               8U
#define SG_BOOT_CMD_START_DOWNLOAD      0x01U
#define SG_BOOT_CMD_VERIFY_CHECKSUM     0x06U
#define SG_BOOT_PACKET_SIZE             256U
#define SG_BOOT_DATA_PER_PACKET         253U
#define SG_BOOT_CHUNK_SIZE              8U
#define SG_BOOT_CHUNK_DELAY_MS          10U
/*
 * 《固件更新协议_update》：SIZE / 整包 CHK 均为大端；必须填真实 bin 长度。
 * 末包线上仍用 0xFF 填满 253，但包校验/整包校验均不含填充字节。
 * 0 = 大端（现行文档）；1 = 小端（旧文档，勿用）。
 */
#ifndef SG_BOOT_PARAM_LITTLE_ENDIAN
#define SG_BOOT_PARAM_LITTLE_ENDIAN     0U
#endif
#define SG_BOOT_PACKET_ACK_TIMEOUT_MS   2000U
#define SG_BOOT_PACKET_MAX_RETRY        3U
#define SG_BOOT_START_DOWNLOAD_MAX_RETRY 3U
#define SG_BOOT_VERIFY_WAIT_MS          2000U
#define SG_BOOT_CMD_TIMEOUT_MS          2000U
/* 对端备份区上限：128KB - 4（协议 update） */
#define SG_BOOT_FW_MAX_SIZE             0x0001FFFCU
/*
 * 升级发包摘要 / Keil Watch 缓冲（g_sg_upg_last_wire、tx_log、帧镜像）。
 * 量产默认关，省 RAM；联调核对线包时再改 1。
 * TODO(cleanup): Watch/tx_log 联调缓冲；量产保持 0，无需求可删相关结构与 store 函数。
 */
#ifndef SG_BOOT_TX_LOG_ENABLE
#define SG_BOOT_TX_LOG_ENABLE           0U
#endif
#define SG_BOOT_TX_LOG_MAX              256U
#ifndef SG_UPG_KEIL_WATCH
#define SG_UPG_KEIL_WATCH               0U  /* 0=不刷 g_sg_upg_frame 镜像字段，仅保留 peer_status */
#endif

/* SPAD 对端固件缓存（与 B 区/拓展 Boot 0x08023000 分离） */
#define SG_FW_FLASH_BASE_ADDR           0x08028000U
#define SG_FW_FLASH_MAX_SIZE            0x00018000U  /* 至 0x08040000：96KB */

/*
 * Flash 触发对端固件升级（main 每圈读 0x5520；正式路径，非联调临时）。
 * 写入口：CDB arm_spad_image / 产线预烧 / J-Link；真正 UART 升靠 try_upgrade 轮询。
 * 占用原“车厂软件版本”规划区 0x08005520（控制区表未用、代码已注释不读）
 *
 * | 地址           | 长度 | 含义 |
 * | 0x08005520     | 4B   | 魔数：AAAABBBB=首次烧录(Boot)；AABBCCDD=对端APP OTA(须握手) |
 * | 0x08005524     | 4B   | 升级包 size（字节）；须与烧到 SG_FW_FLASH_BASE 的长度一致 |
 * | 0x08005528     | 4B   | 结果：进行中 0xABCDABCD；成功 0x0A0B0C0D；失败=sg_status_t |
 * | 0x08005530     | 4B   | 诊断：结束时的 stage（sg_fw_upgrade_state_t） |
 * | 0x08005534     | 4B   | 诊断：失败/结束时的 current_packet（0 起） |
 * | 0x08005538     | 4B   | 诊断：已发送字节 sent_bytes |
 * | 0x0800553C     | 4B   | 诊断：retry_count（开始下载重试） |
 *
 * 失败码（读 0x5528，非 OK/BUSY 魔数时）：
 *   1=PARAM  2=TIMEOUT  3=UART  4=FRAME  5=NACK  6=PEER_ABSENT
 * 注意：0x552C/0x552D 为打火/启流标识，勿占用。
 *
 * 魔数擦除策略（联调）：
 *   SG_FW_UPG_ERASE_MAGIC=0 → 成功/失败都不擦 0x5520，满 3 次失败后本上电不再重试（魔数保留便于 J-Link）
 *   SG_FW_UPG_ERASE_MAGIC=1 → 本轮结束（成功，或失败已满 3 次）后擦掉魔数
 */
#ifndef SG_FW_UPG_ERASE_MAGIC
#define SG_FW_UPG_ERASE_MAGIC           1U   /* 升级结束擦魔数：成功，或失败满 SESSION_MAX_TRY 次 */
#endif
#ifndef SG_FW_UPG_SESSION_MAX_TRY
#define SG_FW_UPG_SESSION_MAX_TRY       3U   /* 整轮升级最多尝试次数（失败才累计） */
#endif
/*
 * APP OTA(AABBCCDD) 成功：落结果/擦魔数后，再等这段时间再 MCU 复位。
 * 给对端 Verify ACK 后拷贝到启动区的窗口；首次烧录不走此路径。
 */
#ifndef SG_FW_UPG_APP_POST_OK_DELAY_MS
#define SG_FW_UPG_APP_POST_OK_DELAY_MS  5000U
#endif
/*
 * 对端应答失败时是否死等（Keil Watch 改 g_sg_upg_debug_halt）。量产必须为 0。
 * TODO(cleanup): 联调死等开关；量产保持 0，验证完可删宏与 halt 变量/死循环。
 */
#ifndef SG_FW_UPG_DEBUG_HALT_ON_ERR
#define SG_FW_UPG_DEBUG_HALT_ON_ERR     0U
#endif
#define SG_FW_UPG_MAGIC_ADDR            0x08005520U
#define SG_FW_UPG_SIZE_ADDR             0x08005524U
#define SG_FW_UPG_RESULT_ADDR           0x08005528U
#define SG_FW_UPG_DIAG_STAGE_ADDR       0x08005530U
#define SG_FW_UPG_DIAG_PACKET_ADDR      0x08005534U
#define SG_FW_UPG_DIAG_SENT_ADDR        0x08005538U
#define SG_FW_UPG_DIAG_RETRY_ADDR       0x0800553CU
#define SG_FW_UPG_MAGIC                 0xAABBCCDDU  /* 《固件更新协议》对端 APP */
#define SG_FW_UPG_MAGIC_FIRST_FLASH     0xAAAABBBBU  /* 《首次烧录协议》对端 Boot */
#define SG_FW_UPG_RESULT_OK             0x0A0B0C0DU  /* 成功：J-Link 见 0D 0C 0B 0A */
#define SG_FW_UPG_RESULT_BUSY           0xABCDABCDU  /* 进行中：J-Link 见 CD AB CD AB */

/* 首次烧录（Sophoton / 无应答）——见《首次烧录协议》 */
#define SG_IAP_FIRST_FRAME_LEN          7U
#define SG_IAP_FIRST_HDR_CTRL           0x55U
#define SG_IAP_FIRST_HDR_DATA           0x65U
#define SG_IAP_FIRST_CMD_DATA_OR_START  0x82U
#define SG_IAP_FIRST_CMD_FINISH         0x84U
#define SG_IAP_FIRST_DATA_CHUNK         4U
#define SG_IAP_FIRST_PAGE_BYTES         256U
#define SG_IAP_FIRST_START_DELAY_MS     500U
#define SG_IAP_FIRST_PAGE_DELAY_MS      50U
/*
 * 验证版：对齐上位机抓包——页内 7B 帧近乎连发。
 * 先前 TX_GAP=1ms 时一页突发约 63ms；上位机约 24ms。勿改回 1。
 */
#define SG_IAP_FIRST_TX_GAP_MS          0U
/*
 * Boot 标记 0xED：仅供 sg_upgrade_boot_wait_mark() 可选观测；
 * 首次烧录正式路径（A201）不二次 RST、不等 0xED，不以收到标记为开传条件。
 */
#define SG_IAP_FIRST_BOOT_MARK          0xEDU
#ifndef SG_IAP_FIRST_BOOT_MARK_TIMEOUT_MS
#define SG_IAP_FIRST_BOOT_MARK_TIMEOUT_MS  500U
#endif
/* 首次烧录开传前固定延时（默认 2s），再发 Start */
#ifndef SG_IAP_FIRST_POST_ED_DELAY_MS
#define SG_IAP_FIRST_POST_ED_DELAY_MS   2000U
#endif
#define SG_IAP_FIRST_MAX_SIZE           65535U

#define SG_UART_PERIPH              USART1
#define SG_UART_CLK                 RCU_USART1
#define SG_UART_IRQn                USART1_IRQn
#define SG_UART_TX_PORT             GPIOB
#define SG_UART_TX_PIN              GPIO_PIN_15
#define SG_UART_TX_AF               GPIO_AF_4
#define SG_UART_TX_CLK              RCU_GPIOB
#define SG_UART_RX_PORT             GPIOD
#define SG_UART_RX_PIN              GPIO_PIN_0
#define SG_UART_RX_AF               GPIO_AF_5  /* PD0: USART1_RX=AF5（手册） */
#define SG_UART_RX_CLK              RCU_GPIOD

#endif /* SG_CONFIG_H */
