#ifndef __LIFE_CNT_H__
#define __LIFE_CNT_H__

/*
 * 桩：boot/LOG/life_cnt.h。
 *
 * 与真实头保持一致（结构体布局、magic、flag、接口），唯一的差别是
 * LIFE_CNT_FLASH_ADDR：真实值是 Flash 绝对地址 0x08005640，主机上不
 * 存在该地址，必须映射进进程内的 g_fake_flash。
 *
 * 映射细节：
 *   真实 0x08005640 位于页 0x08005400 内，页内偏移 0x240。
 *   这里用 &g_fake_flash[0x240]，让 flash_page_head() 得到的"页首"
 *   正好是 g_fake_flash 的起始（0x400 对齐），页内偏移同样是 0x240，
 *   从而完整复现真实布局（24 字节块跨页边界与否、RMW 偏移都一致）。
 *
 * 这里用 uintptr_t 而不是 (uint32_t)(uintptr_t)：
 *   life_cnt.c 里是 memcpy(out, (const void *)LIFE_CNT_FLASH_ADDR, ...)，
 *   在 64 位 Ubuntu（默认 PIE，静态数组地址可能高于 4 GB）上截断成
 *   uint32_t 会得到非法指针直接段错误。uintptr_t 在 32 位 Windows 上
 *   本来就是 32 位，行为不变；在 64 位上仍指向真实数组。
 *   其余"绝对地址 / 页首"的 32 位运算在 mock_flash.c 里按模 2^32
 *   做差得到页内偏移，因此两种平台结果一致。
 */

#include <stdint.h>
#include <stdbool.h>

#define LIFE_CNT_MAGIC               (0x4C494645UL) /* 'LIFE' */
#define LIFE_CNT_FLAG_MISMATCH       (1UL << 0)

/* 真实页内偏移：0x08005640 - 0x08005400 = 0x240 */
#define LIFE_CNT_FLASH_OFFSET        (0x240U)

extern uint8_t g_fake_flash[4096];
#define LIFE_CNT_FLASH_ADDR          ((uintptr_t)&g_fake_flash[LIFE_CNT_FLASH_OFFSET])

typedef struct {
    uint32_t magic;
    uint32_t boot_cnt;
    uint32_t ota_cnt;
    uint32_t app_cnt;
    uint32_t flags;
    uint32_t crc;
} life_cnt_flash_t;

typedef struct {
    uint32_t boot_cnt;
    uint32_t ota_cnt;
    uint32_t app_cnt;
    uint32_t flags;
    uint8_t  valid;
    uint8_t  mismatch;
} life_cnt_ram_t;

extern life_cnt_ram_t g_life_cnt;

void     life_cnt_app_on_entry(void);
void     life_cnt_boot_on_por(void);
void     life_cnt_boot_on_ota(void);
uint32_t life_cnt_get_power_on(void);
uint16_t life_cnt_get_power_on_u16(void);
bool     life_cnt_is_mismatch(void);

#endif /* __LIFE_CNT_H__ */
