#ifndef __LOG_BASE_H__
#define __LOG_BASE_H__

#include <stdint.h>
#include <stdbool.h>

#define E2P_MAGIC_NUMBER                 (0x12345678)

#pragma pack(push, 2)
typedef struct log_ctrl_struct
{
    uint16_t format_version_addr;
    uint16_t write_pointer_addr;
    uint16_t min_write;
    uint16_t max_write;
    uint16_t single_log_len;
    uint16_t header_len;
    uint16_t end_addr;
    uint16_t upload_log_len;
} log_ctrl_t;
#pragma pack(pop)

uint16_t log_header_init(log_ctrl_t *log_ctrl, uint8_t *header, uint16_t len);
void log_save_write_pointer(log_ctrl_t *log_ctrl, uint16_t e2p_log_write_pointer);
bool log_read_write_pointer(log_ctrl_t *log_ctrl, uint16_t *e2p_log_write_pointer);
uint16_t log_ring_write_by_addr(log_ctrl_t *log_ctrl, uint16_t e2p_log_write_pointer, uint8_t *buf, uint16_t len);
uint16_t log_ring_write(log_ctrl_t *log_ctrl, uint8_t *buf, uint16_t len);

bool log_read_any_length(log_ctrl_t *log_ctrl, uint32_t addr, uint8_t *buf, uint16_t len);
uint16_t get_log_upload_addr_ex(log_ctrl_t *log_ctrl, uint16_t next_write_log_addr);
uint16_t get_log_upload_addr(log_ctrl_t *log_ctrl);
void log_flush_uart_after_e2p(void);

#endif
