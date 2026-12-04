#ifndef __LOG_ALARM_H__
#define __LOG_ALARM_H__

#include <stdint.h>
#include <stdbool.h>
#include "log_base.h"

#define ALARM_SOURCE_MCU                 (0U)
#define ALARM_SOURCE_SG                  (1U)
#define ALARM_EVENT_OCCUR                (0U)
#define ALARM_EVENT_CLEAR                (1U)

#ifndef ALARM_LOG_LENGTH
#define ALARM_LOG_LENGTH                 (0x0180U)  /* CDB 0x21 窗口：12×32B=384 */
#endif

void init_alarm_log(void);
void write_alarm_log(uint8_t source, uint8_t event, uint8_t code, uint8_t severity,
                     uint8_t ch_bitmap, uint32_t snapshot, uint32_t sg_bitmap);
void write_alarm_log_sg_diff(uint32_t prev_bitmap, uint32_t new_bitmap,
                             const uint8_t *payload, uint16_t plen);

/** 镜像最近边沿到 I2C 0x1040（写环前后均可；升级占线跳过 E2P 时仍刷新） */
void alarm_detail_i2c_update(uint8_t source, uint8_t event, uint8_t code, uint8_t severity,
                             uint8_t ch_bitmap, uint32_t snapshot, uint32_t sg_bitmap);
/** 按当前摘要位 / SG bitmap 刷新 0x104E flags 活跃位 */
void alarm_detail_i2c_refresh_flags(void);

uint16_t get_alarm_log_upload_addr(void);
bool alarm_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len);

#endif
