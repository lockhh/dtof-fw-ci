#ifndef MOCK_EEPROM_H
#define MOCK_EEPROM_H

/*
 * 假 EEPROM（64 KB）与失败注入开关。
 * 地址空间 0x0000~0xFFFF，与 e2p_* 接口的 uint16_t 地址一致。
 */

#include <stdint.h>
#include <stdbool.h>

#define FAKE_EEPROM_SIZE  (64U * 1024U)

extern uint8_t g_fake_eeprom[FAKE_EEPROM_SIZE];

/* 失败注入：非 0 时所有读/写返回 false（不修改数据） */
extern int g_mock_e2p_read_fail;
extern int g_mock_e2p_write_fail;

/* 调用计数（用于断言"写指针是否落盘""是否发生重写头"） */
extern uint32_t g_mock_e2p_read_calls;
extern uint32_t g_mock_e2p_write_calls;
extern uint32_t g_mock_e2p_bytes_written;

/* systick.h 的 delay_1ms 是空实现（只计数），由 mock_eeprom.c 提供 */
extern uint32_t g_mock_delay_calls;
void delay_1ms(uint32_t ms);

/* 全部填 0xFF（空 EEPROM），并复位开关/计数 */
void mock_eeprom_reset(void);

/* 小端读取/写入 16 位字段，供测试构造指针对 */
void mock_eeprom_put_u16(uint16_t addr, uint16_t value);
uint16_t mock_eeprom_get_u16(uint16_t addr);

#endif /* MOCK_EEPROM_H */
