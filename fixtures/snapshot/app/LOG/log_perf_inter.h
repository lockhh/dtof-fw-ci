#ifndef __LOG_PERF_INTER_H__
#define __LOG_PERF_INTER_H__

#include <stdint.h>
#include "log_perf.h"

#define PERF_LOG_PERIOD_OF_MSECONDS      (5*60*1000)
#define PERF_LOG_WRITE_POINTER_PERIOD    (30*60*1000)
#define E2P_PERF_LOG_FORMAT_VERSION_ADDR (0x7000)
#define E2P_PERF_LOG_WRITE_POINTER_ADDR  (0x7002)
#define E2P_PERF_LOG_READ_POINTER_ADDR   (0x7004)
#define E2P_PERF_LOG_COUNTER_ADDR        (0x7006)
#define MIN_E2P_PERF_LOG_WRITE           (0x7040)
#define MAX_E2P_PERF_LOG_WRITE           (0xBFC0)
#define SINGLE_E2P_PERF_LOG_LENGTH       (64)

#pragma pack(push, 1)
typedef struct adc_channel_struct
{
    uint16_t max_adc_value;
    uint16_t min_adc_value;
} adc_channel_t;

typedef struct temp_log_struct
{
    uint8_t max_temp_value;
    uint8_t min_temp_value;
} temp_log_t;

typedef struct mpd_log_struct
{
    uint16_t max_mpd_value;
    uint16_t min_mpd_value;
} mpd_log_t;

typedef struct perf_log_struct
{
    uint32_t run_time;
    uint32_t time;
    adc_channel_t adc_value[10];
    temp_log_t spad_temp;
    temp_log_t ldd_temp;
    temp_log_t ntc_temp;
    temp_log_t mcu_chip_temp;
    mpd_log_t mpd_total;
    mpd_log_t mpd_bg;
} perf_log_t;
#pragma pack(pop)

extern uint16_t e2p_perf_log_write_pointer;

#endif
