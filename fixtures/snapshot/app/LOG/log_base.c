#include "bl24c256.h"
#include "systick.h"
#include "board_hw_config.h"
#include "log_base.h"
#if ENABLE_SG_UART
#include "sg_api.h"
#endif

void log_flush_uart_after_e2p(void)
{
#if ENABLE_SG_UART
    sg_api_poll();
#endif
}

uint16_t log_header_init(log_ctrl_t *log_ctrl, uint8_t *header, uint16_t len)
{
    uint16_t e2p_log_write_pointer = 0;
    e2p_read(log_ctrl->write_pointer_addr, (uint8_t*)&e2p_log_write_pointer, 2);

    if((e2p_log_write_pointer > log_ctrl->max_write) || (e2p_log_write_pointer < log_ctrl->min_write))
    {
        e2p_write_any_lenth(log_ctrl->format_version_addr, header, len);
        log_flush_uart_after_e2p();
        /* 头里已写入 min_write；不要把读到的 0xFFFF 再交给后续写 */
        e2p_log_write_pointer = log_ctrl->min_write;
    }

    return e2p_log_write_pointer;
}

void log_save_write_pointer(log_ctrl_t *log_ctrl, uint16_t e2p_log_write_pointer)
{
    e2p_write_any_lenth(log_ctrl->write_pointer_addr, (uint8_t*)&e2p_log_write_pointer, 2);
    log_flush_uart_after_e2p();
}

bool log_read_write_pointer(log_ctrl_t *log_ctrl, uint16_t *e2p_log_write_pointer)
{
    return e2p_read(log_ctrl->write_pointer_addr, (uint8_t*)e2p_log_write_pointer, 2);
}

uint16_t __attribute__((noinline)) log_write_pointer_verify(log_ctrl_t *log_ctrl, uint16_t e2p_log_write_pointer)
{
    uint16_t log_write_pointer = e2p_log_write_pointer;
    uint16_t write_offset = (e2p_log_write_pointer > log_ctrl->header_len) ? (e2p_log_write_pointer - log_ctrl->header_len) : 0U;

    if((write_offset % log_ctrl->single_log_len) != 0)
    {
        log_write_pointer = log_ctrl->header_len + (write_offset / log_ctrl->single_log_len) * log_ctrl->single_log_len;
    }

    if((e2p_log_write_pointer < log_ctrl->min_write) ||
       (e2p_log_write_pointer >= log_ctrl->max_write + log_ctrl->single_log_len))
    {
        log_write_pointer = log_ctrl->min_write;
    }

    return log_write_pointer;
}

uint16_t __attribute__((noinline)) log_ring_write_by_addr(log_ctrl_t *log_ctrl, uint16_t e2p_log_write_pointer, uint8_t *buf, uint16_t len)
{
    e2p_log_write_pointer = log_write_pointer_verify(log_ctrl, e2p_log_write_pointer);

    if(e2p_write_any_lenth(e2p_log_write_pointer, buf, len) == true) {
        e2p_log_write_pointer += log_ctrl->single_log_len;
    }
    log_flush_uart_after_e2p();

    return e2p_log_write_pointer;
}

uint16_t log_ring_write(log_ctrl_t *log_ctrl, uint8_t *buf, uint16_t len)
{
    uint16_t e2p_log_write_pointer = 0;
    e2p_read(log_ctrl->write_pointer_addr, (uint8_t*)&e2p_log_write_pointer, 2);

    uint16_t new_log_write_pointer = log_ring_write_by_addr(log_ctrl, e2p_log_write_pointer, buf, len);
    if (new_log_write_pointer != e2p_log_write_pointer) {
        log_save_write_pointer(log_ctrl, new_log_write_pointer);
    }

    return new_log_write_pointer;
}

bool log_read_any_length(log_ctrl_t *log_ctrl, uint32_t addr, uint8_t *buf, uint16_t len)
{
    bool result = true;
    uint32_t ring_size = (uint32_t)log_ctrl->end_addr - (uint32_t)log_ctrl->min_write + 1U;

    /* 逻辑偏移可能把物理地址加过 0xFFFF，必须先折回环内，不能截成 uint16 */
    while((addr > log_ctrl->end_addr) && (ring_size != 0U)) {
        addr -= ring_size;
    }

    if (addr < log_ctrl->min_write)
    {
        return false;
    }

    while (len)
    {
        uint16_t room = (uint16_t)(log_ctrl->end_addr - addr + 1U);
        uint16_t chunk = (len > room) ? room : len;

        result &= e2p_read_any_lenth((uint16_t)addr, buf, chunk);
        log_flush_uart_after_e2p();

        addr += chunk;
        buf  += chunk;
        len  -= chunk;

        if (addr > log_ctrl->end_addr) {
            addr = log_ctrl->min_write;
        }
    }
    return result;
}

uint16_t __attribute__((noinline)) get_log_upload_addr_ex(log_ctrl_t *log_ctrl, uint16_t next_write_log_addr)
{
    uint16_t next_write_addr = log_write_pointer_verify(log_ctrl, next_write_log_addr);
    uint32_t ring_size = (uint32_t)log_ctrl->end_addr - (uint32_t)log_ctrl->min_write + 1U;
    uint16_t filled = (uint16_t)(next_write_addr - log_ctrl->min_write);
    uint8_t peek_tail = 0xFF;
    uint16_t tail_addr = (uint16_t)((log_ctrl->end_addr + 1U) - log_ctrl->upload_log_len);
    int32_t start;

    (void)e2p_read(tail_addr, &peek_tail, 1);

    /* 从未绕环、且还不满一个 CDB 窗口：从区首传，避免文件头补 0xFF */
    if((peek_tail == 0xFFU) && (filled <= log_ctrl->upload_log_len))
    {
        return log_ctrl->min_write;
    }

    /* 已写满窗口或已绕环：写指针往前一个窗口；跨过区首时由读函数折回区尾 */
    start = (int32_t)next_write_addr - (int32_t)log_ctrl->upload_log_len;
    if(start < (int32_t)log_ctrl->min_write) {
        start += (int32_t)ring_size;
    }
    return (uint16_t)start;
}

uint16_t get_log_upload_addr(log_ctrl_t *log_ctrl)
{
    uint16_t next_write_log_addr = log_ctrl->min_write;

    delay_1ms(3);
    if(log_read_write_pointer(log_ctrl, &next_write_log_addr) == false)
    {
        return log_ctrl->min_write;
    }

    return get_log_upload_addr_ex(log_ctrl, next_write_log_addr);
}
