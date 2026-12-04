#ifndef __LOG_OP_H__
#define __LOG_OP_H__

#include <stdint.h>
#include <stdbool.h>
#include "log_base.h"

#define OTA_OP_CODE                      (0x03)
#define OTP_OP_CODE                      (0x04)

/** 操作日志 reg：SPAD UART 升级收尾（与 Flash 结果区 0x08005528 对应） */
#define SG_UPG_OP_LOG_REG_ADDR           (0x5528U)
/** config_val bit0：本条之后将 MCU 复位 */
#define SG_UPG_OP_FLAG_MCU_RESET         (0x00000001U)
/** config_val bit1：首次烧录 AAAABBBB（否则 APP OTA AABBCCDD） */
#define SG_UPG_OP_FLAG_FIRST_FLASH       (0x00000002U)

#define EXECUTE_SLEEP_REG_ADDR           (0xfeac)
#define SLEEP_STATUS                     (0xabcdef12)
#define WAKEUP_STATUS                    (0x98765432)

#ifndef OPERATION_LOG_LENGTH
#define OPERATION_LOG_LENGTH             (0x0694U)
#endif

#define E2P_APPLY_CFG_RESULT_ADDR        (0xC008)
#define APPLY_CFG_RESULT_MAGIC           (0xA5U)

void init_op_log(void);
void write_op_log_ex(uint16_t reg_addr, uint16_t failed_code, uint32_t config_val, uint32_t original_val, uint32_t readback_val);
void write_op_log(uint16_t reg_addr, uint32_t val);
void write_cdb_log(uint16_t reg_addr, uint32_t original_val, uint32_t readback_val, uint8_t opcode, uint8_t code);
/**
 * @brief SPAD UART 升级收尾操作日志（opcode=OTA）。
 *        original_val=size，readback_val=魔数，failed_code=0 成功否则 sg_status_t，
 *        config_val 见 SG_UPG_OP_FLAG_*。须在擦魔数后调用（避免 bus_busy 挡写）。
 */
void write_sg_upgrade_op_log(uint16_t failed_code, uint32_t size, uint32_t magic, uint32_t flags);
void write_apply_cfg_result(uint8_t failed, uint8_t fail_step);

uint16_t get_operate_log_upload_addr(void);
bool operation_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len);

#endif
