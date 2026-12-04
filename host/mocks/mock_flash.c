/*
 * 假 Flash 实现
 * =============
 * 真实life_cnt.c 只通过三个原语碰 Flash：
 *   flash_page_head(addr)                  → 页首绝对地址
 *   flash_read_1k_and_erase_uint8(page,buf)→ 读整页（真实实现会先擦除）
 *   program_flash_1k(page,buf)             → 整页写回，成功返回 FMC_READY
 *
 * 主机上把"绝对地址"落在 g_fake_flash 里（见 stubs/life_cnt.h 的映射）。
 *
 * 64 位 Linux 上进程内地址可能 > 4 GB，而接口参数是 uint32_t，因此
 * 所有地址差都按 uint32_t 模 2^32 计算：
 *     off = (uint32_t)start - (uint32_t)(uintptr_t)g_fake_flash
 * 对"同一个数组内"的地址，这个差值与真实偏移完全一致（低 32 位相同），
 * 不会因为截断而算错页内偏移。
 */

#include <string.h>

#include "bootloader.h"
#include "mock_flash.h"

uint8_t g_fake_flash[FAKE_FLASH_SIZE] __attribute__((aligned(1024)));

int      g_mock_program_fail = 0;
int      g_mock_read_fail = 0;
int      g_mock_page_head_zero = 0;
uint32_t g_mock_program_calls = 0;
uint32_t g_mock_read_calls = 0;

/* 把绝对地址换算成 g_fake_flash 下标；越界返回 -1 */
static int32_t flash_offset(uint32_t addr, uint32_t len)
{
    uint32_t base = (uint32_t)(uintptr_t)g_fake_flash;
    uint32_t off = addr - base;

    if ((off > (uint32_t)FAKE_FLASH_SIZE) ||
        (len > ((uint32_t)FAKE_FLASH_SIZE - off))) {
        return -1;
    }
    return (int32_t)off;
}

void mock_flash_reset(void)
{
    memset(g_fake_flash, 0xFF, sizeof(g_fake_flash));
    g_mock_program_fail = 0;
    g_mock_read_fail = 0;
    g_mock_page_head_zero = 0;
    g_mock_program_calls = 0;
    g_mock_read_calls = 0;
}

void mock_flash_fill(uint8_t value)
{
    memset(g_fake_flash, (int)value, sizeof(g_fake_flash));
}

uint32_t flash_page_head(uint32_t addr)
{
    if (g_mock_page_head_zero != 0) {
        return 0U;
    }
    return addr & ~(uint32_t)(FLASH_PAGE_SIZE - 1UL);
}

uint8_t flash_read_1k_and_erase_uint8(uint32_t start_addr, uint8_t *buf)
{
    int32_t off;

    g_mock_read_calls++;

    if (g_mock_read_fail != 0) {
        return 0U;
    }
    if (buf == NULL) {
        return 0U;
    }
    /* 真实实现要求页首 1 KB 对齐 */
    if ((start_addr & (uint32_t)(FLASH_PAGE_SIZE - 1UL)) != 0U) {
        return 0U;
    }

    off = flash_offset(start_addr, (uint32_t)FLASH_PAGE_SIZE);
    if (off < 0) {
        return 0U;
    }

    memcpy(buf, &g_fake_flash[off], (size_t)FLASH_PAGE_SIZE);
    /* 真实实现会擦除该页（擦后全 0xFF）；这里不擦，由 program_flash_1k
     * 整页写回覆盖，语义等价且便于测试观察"读-改-写"中间态。 */
    return 1U;
}

fmc_state_enum program_flash_1k(uint32_t start_addr, uint8_t *p_data)
{
    int32_t off;

    g_mock_program_calls++;

    if (g_mock_program_fail != 0) {
        return FMC_ERROR;
    }
    if (p_data == NULL) {
        return FMC_ERROR;
    }
    /* 题面要求：校验页首是否 1 KB 对齐，不对齐直接失败 */
    if ((start_addr & (uint32_t)(FLASH_PAGE_SIZE - 1UL)) != 0U) {
        return FMC_ERROR;
    }

    off = flash_offset(start_addr, (uint32_t)FLASH_PAGE_SIZE);
    if (off < 0) {
        return FMC_ERROR;
    }

    memcpy(&g_fake_flash[off], p_data, (size_t)FLASH_PAGE_SIZE);
    return FMC_READY;
}
