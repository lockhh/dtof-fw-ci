#ifndef __LOG_PERF_H__
#define __LOG_PERF_H__

#include <stdint.h>
#include <stdbool.h>
#include "log_base.h"

#ifndef PERFORMANCE_LOG_LENGTH
#define PERFORMANCE_LOG_LENGTH           (0x08A0U)
#endif

extern uint16_t e2p_perf_log_write_pointer;

void init_perf_log(void);
void collect_per_log(void);
void write_the_perf_log_to_e2p(void);
void write_fct_warning_log_to_e2p(void);
void perf_log_save_write_pointer(void);

uint16_t get_perf_log_upload_addr(void);
bool performance_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len);

void read_perf_e2plog(void);

#endif
