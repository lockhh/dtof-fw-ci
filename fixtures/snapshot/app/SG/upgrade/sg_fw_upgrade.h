/**
 * @file sg_fw_upgrade.h
 * @brief 对端固件烧录/升级入口（本板作发送端）。两套协议勿混用：
 *
 * | Flash 魔数(0x08005520) | 文档              | 对端状态 | 波特率 | 应答 | 前置条件        |
 * | AABBCCDD               | 《固件更新协议》 | APP      | 115200 | 有   | 须先 LADA 握手；成功后延时再 MCU 复位 |
 * | AAAABBBB               | 《首次烧录协议》 | Boot     | 195312 | 无   | 不握手；BOOT_MODE=0 + 固定延时（不等 0xED） |
 *
 * 整轮失败最多 SG_FW_UPG_SESSION_MAX_TRY 次；是否擦魔数见 SG_FW_UPG_ERASE_MAGIC
 *（SG_FW_UPG_ERASE_MAGIC：1=成功/失败结束都擦魔数）。
 *
 * 结果区复用同一套 sg_status_t / 0x0A0B0C0D(OK) / 0xABCDABCD(BUSY) / 诊断地址。
 */
#ifndef SG_FW_UPGRADE_H
#define SG_FW_UPGRADE_H

#include <stdint.h>
#include <stdbool.h>
#include "sg_protocol.h"

typedef enum {
    SG_FW_UPGRADE_IDLE = 0,
    SG_FW_UPGRADE_START,
    SG_FW_UPGRADE_TRANSFER,
    SG_FW_UPGRADE_VERIFY,
    SG_FW_UPGRADE_DONE,
    SG_FW_UPGRADE_FAILED
} sg_fw_upgrade_state_t;

typedef struct {
    sg_fw_upgrade_state_t state;
    sg_status_t last_status;
    uint32_t total_size;
    uint32_t sent_bytes;
    uint16_t total_packets;
    uint16_t current_packet;
    uint8_t retry_count;
    /** 《固件更新协议》应答 STATUS；首次烧录无应答可忽略 */
    uint8_t peer_rsp_status;
} sg_fw_upgrade_info_t;

typedef void (*sg_fw_upgrade_progress_fn)(uint32_t sent_bytes, uint32_t total_bytes, void *user_ctx);

/**
 * @brief 升级失败告警回调（预留接告警日志）。
 * @param err_code  如 SG_ERR_PEER_ABSENT / SG_ERR_TIMEOUT / SG_ERR_NACK / SG_ERR_UART
 * @param retry_count 已尝试次数（开始下载阶段）
 * @param user_ctx  注册时传入的上下文
 */
typedef void (*sg_fw_upgrade_alarm_fn)(sg_status_t err_code, uint8_t retry_count, void *user_ctx);

uint32_t sg_fw_calc_checksum(const uint8_t *data, uint32_t size);
uint16_t sg_fw_calc_packet_count(uint32_t firmware_size);
sg_status_t sg_fw_upgrade_get_info(sg_fw_upgrade_info_t *info);

/**
 * 升级进度 / 校验（业务用；也可 Keil Watch）：
 *   g_sg_upg_info       进度（state/last_status/current_packet…）
 *   g_sg_upg_chk_flash  Flash 源累加和
 *   g_sg_upg_chk_tx     已 ACK 发送缓冲真实载荷累加和（应与 flash 一致）
 * 帧镜像 / last_wire / debug_halt 受 SG_UPG_KEIL_WATCH、SG_BOOT_TX_LOG_ENABLE、
 * SG_FW_UPG_DEBUG_HALT_ON_ERR 控制，量产默认关闭。
 */
extern volatile sg_fw_upgrade_info_t g_sg_upg_info;
extern volatile uint32_t g_sg_upg_chk_flash;
extern volatile uint32_t g_sg_upg_chk_tx;
#if SG_FW_UPG_DEBUG_HALT_ON_ERR
extern volatile uint8_t g_sg_upg_debug_halt;
#endif

/** @brief 注册升级失败告警回调；fn=NULL 表示取消 */
void sg_fw_upgrade_register_alarm(sg_fw_upgrade_alarm_fn fn, void *user_ctx);

/** @brief 常规升级（有应答） */
sg_status_t sg_fw_upgrade(const uint8_t *firmware, uint32_t size,
                          sg_fw_upgrade_progress_fn progress_cb, void *user_ctx);

/** @brief 从 Flash 常规升级 */
sg_status_t sg_fw_upgrade_from_flash(uint32_t flash_addr, uint32_t size,
                                     sg_fw_upgrade_progress_fn progress_cb, void *user_ctx);

/** @brief 首次烧录 Sophoton（无应答，强制 195312；size≤65535） */
sg_status_t sg_fw_upgrade_first_flash(const uint8_t *firmware, uint32_t size,
                                      sg_fw_upgrade_progress_fn progress_cb, void *user_ctx);

/** @brief 从 Flash 首次烧录 */
sg_status_t sg_fw_upgrade_first_from_flash(uint32_t flash_addr, uint32_t size,
                                           sg_fw_upgrade_progress_fn progress_cb,
                                           void *user_ctx);

/**
 * @brief CDB 已将裸 SPAD bin 写入 SG_FW_FLASH_BASE 后调用：写 size + 魔数，
 *        并清除本上电“会话停用”标志，供 main 中 sg_try_upgrade_from_flash_flag() 触发 UART 升级。
 * @param size  真实 bin 长度（字节）
 * @param magic SG_FW_UPG_MAGIC(AABBCCDD=对端APP) 或 SG_FW_UPG_MAGIC_FIRST_FLASH(AAAABBBB=对端Boot)
 */
sg_status_t sg_fw_upgrade_arm_spad_image(uint32_t size, uint32_t magic);

/**
 * @brief 主循环轮询 0x5520 升级触发（业务正式路径，非联调临时）。
 *        AAAABBBB：首次烧录，不握手；BOOT_MODE=0 + 固定延时后开传（不等 0xED）；
 *        AABBCCDD：对端 APP OTA，握手成功后再升；成功则落 Flash 后延时并 MCU 复位。
 *        CDB/上位机经 arm_spad_image 写 size+魔数后，由本函数发起 UART 升级。
 *        结果写 0x5528 及诊断区。
 */
void sg_try_upgrade_from_flash_flag(void);

/**
 * @brief 升级占用/待占用 UART。
 *        AAAABBBB：魔数有效即 true（跳过握手/apply）；
 *        AABBCCDD：仅握手成功后为 true（握手前让出总线）。
 *        main 为 true 时应暂停 LADA apply/温度。
 */
bool sg_fw_upgrade_bus_busy(void);

#endif /* SG_FW_UPGRADE_H */
