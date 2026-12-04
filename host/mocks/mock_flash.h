#ifndef MOCK_FLASH_H
#define MOCK_FLASH_H

/*
 * 假 Flash（1 KB 页 × 4）与失败注入开关。
 * 依赖 stubs/bootloader.h 里的 g_fake_flash。
 */

#include <stdint.h>

/* 失败注入：非 0 时 program_flash_1k 返回 FMC_ERROR 且不落盘 */
extern int g_mock_program_fail;
/* 失败注入：非 0 时 flash_read_1k_and_erase_uint8 返回 0 且不拷贝 */
extern int g_mock_read_fail;
/* 失败注入：非 0 时 flash_page_head 返回 0（life_cnt.c 会直接放弃写回） */
extern int g_mock_page_head_zero;

/* 调用计数，用于断言"确实发生了 RMW/写回" */
extern uint32_t g_mock_program_calls;
extern uint32_t g_mock_read_calls;

/* 清空假 Flash 为 0xFF，并复位所有注入开关/计数 */
void mock_flash_reset(void);

/* 整片填充指定字节（0x00 常用于"已写过的页"） */
void mock_flash_fill(uint8_t value);

#endif /* MOCK_FLASH_H */
