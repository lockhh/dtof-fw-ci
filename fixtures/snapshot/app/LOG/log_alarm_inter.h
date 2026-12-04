#ifndef __LOG_ALARM_INTER_H__
#define __LOG_ALARM_INTER_H__

#include <stdint.h>
#include "log_alarm.h"

#define ALARM_LOG_TYPE                   (0x05)
#define E2P_ALARM_LOG_FORMAT_VERSION_ADDR (0x2000)
#define E2P_ALARM_LOG_WRITE_POINTER_ADDR  (0x2002)
#define E2P_ALARM_LOG_READ_POINTER_ADDR   (0x2004)
#define E2P_ALARM_LOG_COUNTER_ADDR        (0x2006)
#define MIN_E2P_ALARM_LOG_WRITE           (0x2040)
#define MAX_E2P_ALARM_LOG_WRITE           (0x6FE0)
#define SINGLE_E2P_ALARM_LOG_LENGTH       (32)
#define SG_ALARM_CODE_MAX                 (18U)

#pragma pack(push, 1)
typedef struct alarm_e2p_log_struct
{
    uint32_t magic_num;
    uint8_t  Log_type;
    uint32_t run_time;
    uint32_t time;
    uint8_t  source;
    uint8_t  event;
    uint8_t  code;
    uint8_t  severity;
    uint8_t  ch_bitmap;
    uint32_t snapshot;
    uint32_t sg_bitmap;
    uint32_t power_on_cnt;   /* = Flash app_cnt */
    uint16_t reserved;
} alarm_e2p_log_t;
#pragma pack(pop)

#endif
