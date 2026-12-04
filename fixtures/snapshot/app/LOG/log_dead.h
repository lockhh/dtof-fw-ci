#ifndef __LOG_DEAD_H__
#define __LOG_DEAD_H__

#include <stdint.h>
#include <stdbool.h>
#include "log_base.h"

#define CRASH_RESET_TYPE_NONE            (0x00)
#define NMI_ERROR_FAULT_OF_THE_RESET_TYPE (0x01)
#define ASSERT_OF_THE_RESET_TYPE         (0x02)
#define HARD_FAULT_OF_THE_RESET_TYPE     (0x03)
#define MEM_MANAGER_OF_THE_RESET_TYPE    (0x04)
#define BUS_FAULT_OF_THE_RESET_TYPE      (0x05)
#define USE_FAULT_OF_THE_RESET_TYPE      (0x06)
#define SVC_FAULT_OF_THE_RESET_TYPE      (0x07)
#define PEND_SV_FAULT_OF_THE_RESET_TYPE  (0x08)
#define FPU_ERROR_FAULT_OF_THE_RESET_TYPE (0x09)

void init_dead_log(void);
void abnormal_interrupt_log_record(uint8_t reset_type);

uint16_t get_crash_log_upload_addr(void);
bool crash_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len);

#endif
