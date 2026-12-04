/*
 * 假 EEPROM（BL24C256，64 KB 地址空间）
 * ====================================
 * log_base.c 只依赖 4 个 EEPROM 原语：
 *   e2p_read / e2p_write / e2p_write_any_lenth / e2p_read_any_lenth
 * 真实实现走 I2C + 页写拆分；主机上用一块内存数组，语义按"理想 EEPROM"：
 *   - 越界（addr + len > 65536）返回 false，不触碰内存；
 *   - 不模拟 128 字节页写限制（log_base.c 的 len 都 ≤ 32）；
 *   - 可注入读/写失败，用于覆盖 log_base.c 的失败分支。
 */

#include <string.h>

#include "mock_eeprom.h"

uint8_t g_fake_eeprom[FAKE_EEPROM_SIZE];

int      g_mock_e2p_read_fail = 0;
int      g_mock_e2p_write_fail = 0;
uint32_t g_mock_e2p_read_calls = 0;
uint32_t g_mock_e2p_write_calls = 0;
uint32_t g_mock_e2p_bytes_written = 0;
uint32_t g_mock_delay_calls = 0;

/* systick.h 的 delay_1ms：log_base.c 的 get_log_upload_addr() 会调它。
 * 主机上不能真的睡（会让 30+ 个 case 多花几秒），只计数。 */
void delay_1ms(uint32_t ms)
{
    (void)ms;
    g_mock_delay_calls++;
}

void mock_eeprom_reset(void)
{
    memset(g_fake_eeprom, 0xFF, sizeof(g_fake_eeprom));
    g_mock_e2p_read_fail = 0;
    g_mock_e2p_write_fail = 0;
    g_mock_e2p_read_calls = 0;
    g_mock_e2p_write_calls = 0;
    g_mock_e2p_bytes_written = 0;
    g_mock_delay_calls = 0;
}

void mock_eeprom_put_u16(uint16_t addr, uint16_t value)
{
    g_fake_eeprom[addr] = (uint8_t)(value & 0xFFU);
    g_fake_eeprom[(uint16_t)(addr + 1U)] = (uint8_t)(value >> 8);
}

uint16_t mock_eeprom_get_u16(uint16_t addr)
{
    return (uint16_t)((uint16_t)g_fake_eeprom[addr] |
                      ((uint16_t)g_fake_eeprom[(uint16_t)(addr + 1U)] << 8));
}

/* addr + len 是否落在 64 KB 内（用 32 位算，避免溢出回绕） */
static int eeprom_range_ok(uint16_t addr, uint16_t len)
{
    uint32_t end = (uint32_t)addr + (uint32_t)len;

    return (end <= FAKE_EEPROM_SIZE) ? 1 : 0;
}

bool e2p_read(uint16_t mem_address, uint8_t *p_buffer, uint8_t number)
{
    g_mock_e2p_read_calls++;

    if (g_mock_e2p_read_fail != 0) {
        return false;
    }
    if ((p_buffer == NULL) || (number == 0U)) {
        return (number == 0U) ? true : false;
    }
    if (!eeprom_range_ok(mem_address, (uint16_t)number)) {
        return false;
    }

    memcpy(p_buffer, &g_fake_eeprom[mem_address], (size_t)number);
    return true;
}

bool e2p_write(uint16_t mem_address, uint8_t *p_buffer, uint8_t number)
{
    g_mock_e2p_write_calls++;
    g_mock_e2p_bytes_written += (uint32_t)number;

    if (g_mock_e2p_write_fail != 0) {
        return false;
    }
    if ((p_buffer == NULL) || (number == 0U)) {
        return (number == 0U) ? true : false;
    }
    if (!eeprom_range_ok(mem_address, (uint16_t)number)) {
        return false;
    }

    memcpy(&g_fake_eeprom[mem_address], p_buffer, (size_t)number);
    return true;
}

bool e2p_write_any_lenth(uint16_t addr, uint8_t *buf, uint16_t len)
{
    g_mock_e2p_write_calls++;
    g_mock_e2p_bytes_written += (uint32_t)len;

    if (g_mock_e2p_write_fail != 0) {
        return false;
    }
    if ((buf == NULL) || (len == 0U)) {
        return (len == 0U) ? true : false;
    }
    if (!eeprom_range_ok(addr, len)) {
        return false;
    }

    memcpy(&g_fake_eeprom[addr], buf, (size_t)len);
    return true;
}

bool e2p_read_any_lenth(uint16_t addr, uint8_t *buf, uint16_t len)
{
    g_mock_e2p_read_calls++;

    if (g_mock_e2p_read_fail != 0) {
        return false;
    }
    if ((buf == NULL) || (len == 0U)) {
        return (len == 0U) ? true : false;
    }
    if (!eeprom_range_ok(addr, len)) {
        return false;
    }

    memcpy(buf, &g_fake_eeprom[addr], (size_t)len);
    return true;
}
