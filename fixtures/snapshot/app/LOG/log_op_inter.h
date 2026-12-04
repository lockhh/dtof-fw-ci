#ifndef __LOG_OP_INTER_H__
#define __LOG_OP_INTER_H__

#include <stdint.h>
#include "log_op.h"

#define OPERATION_LOG_TYPE               (0x03)
#define CONFIGURATION_OP_CODE            (0x02)
#define E2P_OP_LOG_FORMAT_VERSION_ADDR   (0xC000)
#define E2P_OP_LOG_WRITE_POINTER_ADDR    (0xC002)
#define E2P_OP_LOG_READ_POINTER_ADDR     (0xC004)
#define E2P_OP_LOG_COUNTER_ADDR          (0xC006)
#define MIN_E2P_OP_LOG_WRITE             (0xC040)
#define MAX_E2P_OP_LOG_WRITE             (0xEFE0)
#define SINGLE_E2P_OP_LOG_LENGTH         (32)

#pragma pack(push, 1)
typedef struct i2c1_op_log_struct
{
    uint32_t magic_num;
    uint8_t Log_type;
    uint32_t run_time;
    uint32_t time;
    uint8_t opcode;
    uint16_t reg_addr;
    uint16_t failed_code;
    uint32_t config_val;
    uint32_t original_val;
    uint32_t readback_val;
    uint16_t power_on_cnt;   /* app_cnt 低 16 位（槽长仅多 2B） */
} i2c1_op_log_t;
#pragma pack(pop)

#endif
