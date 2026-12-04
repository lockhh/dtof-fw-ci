#include <string.h>
#include "gd32a50x.h"
#include "systick.h"
#include "bl24c256.h"
#include "control.h"
#include "bootloader.h"
#include "alarm_handle_defs.h"
#include "log_dead_inter.h"
#include "life_cnt.h"

char assert_logs[MAX_ASSERT_LEN] = {0};
dead_log_t dead_log_rec = {0};

log_ctrl_t dead_log_ctrl = {
    .format_version_addr = E2P_DEAD_LOG_FORMAT_VERSION_ADDR,
    .write_pointer_addr = E2P_DEAD_LOG_WRITE_POINTER_ADDR,
    .min_write = MIN_E2P_DEAD_LOG_WRITE,
    .max_write = MAX_E2P_DEAD_LOG_WRITE,
    .single_log_len = SINGLE_E2P_DEAD_LOG_LENGTH,
    .header_len = MIN_E2P_DEAD_LOG_WRITE - E2P_DEAD_LOG_FORMAT_VERSION_ADDR,
    .end_addr = MAX_E2P_DEAD_LOG_WRITE + SINGLE_E2P_DEAD_LOG_LENGTH - 1,
    .upload_log_len = 0x0F00U
};

void init_dead_log(void)
{
    uint8_t crash_type;
    uint8_t log_header[] = {0x04, 0x07, 0x40, 0xf0, 0x40, 0xf0, 0x00, 0x00};

    memset(&dead_log_rec, 0, sizeof(dead_log_t));
    (void)log_header_init(&dead_log_ctrl, log_header, sizeof(log_header));

    crash_type = bkp_crash_log_read();
    if(crash_type != CRASH_RESET_TYPE_NONE) {
        abnormal_interrupt_log_record(crash_type);
        delay_1ms(3);
        bkp_clear_crash_log();
    }
}

void __aeabi_assert(const char *expr, const char *file, int line)
{
#ifndef NDEBUG
    char short_file[LIMIT_FILE_NAME_LENGTH] = {0};
    uint32_t file_len = strlen(file);
    uint16_t sz = sizeof(dead_log_t);

    if(file_len > (LIMIT_FILE_NAME_LENGTH - 2U)) {
        memcpy(short_file, &file[file_len - (LIMIT_FILE_NAME_LENGTH - 2U)], LIMIT_FILE_NAME_LENGTH - 2U);
    } else {
        memcpy(short_file, file, file_len);
    }

    memset(&dead_log_rec, 0, sz);
    if(false == judge_if_it_need_to_write_dead_log(expr, &dead_log_rec, short_file, file_len, line)) {
        delay_1ms(2000);
        nvic_system_reset();
        return;
    }

    memset(&dead_log_rec, 0, sz);
    write_dead_log_assert_header(expr, &dead_log_rec, short_file, file_len, line);
    (void)log_ring_write(&dead_log_ctrl, (uint8_t*)&dead_log_rec, sz);

    delay_1ms(2000);
    nvic_system_reset();
#endif
}

bool judge_if_it_need_to_write_dead_log(const char *expr, dead_log_t* log, char* short_file, uint32_t file_len, int line)
{
    (void)expr;
    (void)short_file;
    (void)file_len;

    e2p_read(MIN_E2P_DEAD_LOG_WRITE, (uint8_t*)log, 64);
    if((E2P_DEAD_LOG_TYPE == log->Log_type) &&
       (ASSERT_OF_THE_RESET_TYPE == log->reset_type) &&
       (line == (int)log->assert_file_lineno)) {
        return false;
    }
    return true;
}

void write_dead_log_common_header(dead_log_t* log, uint8_t reset_type)
{
    log->MagicNum = E2P_MAGIC_NUMBER;
    log->Log_type = EXCEPTION_LOG_TYPE;
    log->version_no = LOG_VERSION_NO;
    log->time = run_time.real_time;
    log->opcode = E2P_DEAD_LOG_TYPE;
    log->reset_type = reset_type;
    log->power_on_cnt = life_cnt_get_power_on();
}

void write_dead_log_assert_header(const char *expr, dead_log_t* log, char* short_file, uint32_t file_len, int line)
{
    uint16_t sz;

    write_dead_log_common_header(log, ASSERT_OF_THE_RESET_TYPE);
    sz = (uint16_t)strlen(expr);
    if(sz > 10U) {
        sz = 10U;
    }
    memcpy(log->assert_expr, expr, sz);
    memcpy(&log->assert_file_name, short_file, file_len);
    log->assert_file_lineno = (uint32_t)line;
}

uint32_t calculate_app_checksum(void)
{
    uint32_t flash_app_start_addr = APPLICATIONADDRESS1;
    uint32_t flash_app_fix_length = 40U * FLASH_PAGE_SIZE;
    uint32_t calc_valid_sum = 0U;
    int32_t i;

    for(i = 0; i < (int32_t)flash_app_fix_length; i = i + 4) {
        uint32_t mem_add = flash_app_start_addr + (uint32_t)i;
        uint32_t mem_data = read_flash(mem_add);
        calc_valid_sum += ((mem_data >> 24) & 0xffU) + ((mem_data >> 16) & 0xffU) +
                          ((mem_data >> 8) & 0xffU) + ((mem_data >> 0) & 0xffU);
    }

    return calc_valid_sum;
}

void abnormal_interrupt_log_record(uint8_t reset_type)
{
    uint32_t v[10] = {0};
    uint32_t msp;

    GET_ALL_REGISTERS(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9]);
    msp = v[1];
    memcpy(&dead_log_rec.pc_reg, v, sizeof(uint32_t) * 10U);
    if((msp > MIN_SP_VALUE) && (msp < MAX_SP_VALUE)) {
        uint32_t* stack_frame = (uint32_t*)(msp - 72U);
        memcpy(dead_log_rec.stack_val, stack_frame, 112U);
    }
    dead_log_rec.app_check_sum = calculate_app_checksum();
    write_dead_log_common_header(&dead_log_rec, reset_type);
    (void)log_ring_write(&dead_log_ctrl, (uint8_t*)&dead_log_rec, sizeof(dead_log_t));
}

uint16_t get_crash_log_upload_addr(void)
{
    return get_log_upload_addr(&dead_log_ctrl);
}

bool crash_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len)
{
    return log_read_any_length(&dead_log_ctrl, addr, buf, len);
}
