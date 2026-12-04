/*
 * Flash 生命周期三计数（boot/LOG/life_cnt.c）行为测试
 * ===================================================
 * 被测源码通过 memcpy 直接读绝对地址 LIFE_CNT_FLASH_ADDR（真实 0x08005640），
 * 写回走"整页读-改-写"：flash_read_1k_and_erase_uint8() + program_flash_1k()。
 *
 * 主机侧 stubs/life_cnt.h 把该地址映射到 g_fake_flash[0x240]，
 * 页内偏移 0x240 与真实布局一致（真实页 0x08005400）。
 *
 * 每个 case 自行复位假 Flash 与 g_life_cnt，case 之间无顺序依赖。
 */

#define TF_MODULE "life_cnt"
#include "test_framework.h"

#include <stddef.h>

#include "life_cnt.h"
#include "bootloader.h"
#include "mock_flash.h"

/* 与 stubs/life_cnt.h 中的映射保持一致 */
#define LIFE_CNT_OFFSET   (0x240U)
#define BLOCK_SIZE        (24U)              /* sizeof(life_cnt_flash_t) */

static life_cnt_flash_t *blk(void)
{
    return (life_cnt_flash_t *)(void *)(uintptr_t)LIFE_CNT_FLASH_ADDR;
}

/* 独立重算 magic..flags 的累加和（与被测实现的算法一致，用于校验 crc 自洽） */
static uint32_t calc_crc(const life_cnt_flash_t *p)
{
    const uint32_t *w = (const uint32_t *)p;
    uint32_t s = 0U;
    int i;

    for (i = 0; i < 5; i++) {
        s += w[i];
    }
    return s;
}

/* 在假 Flash 里构造一个 magic/crc 都合法的块（模拟"之前正常写过的状态"） */
static void craft(uint32_t boot, uint32_t ota, uint32_t app, uint32_t flags)
{
    life_cnt_flash_t *p = blk();

    memset(p, 0, sizeof(*p));
    p->magic = LIFE_CNT_MAGIC;
    p->boot_cnt = boot;
    p->ota_cnt = ota;
    p->app_cnt = app;
    p->flags = flags;
    p->crc = calc_crc(p);
}

static void reset_all(void)
{
    mock_flash_reset();
    memset(&g_life_cnt, 0, sizeof(g_life_cnt));
}

/* ------------------------------------------------------------------ */

TEST_CASE(first_power_on)
{
    life_cnt_flash_t *p;

    reset_all();

    /* 假 Flash 全 0xFF：magic 不匹配 → 走默认值（全 0 计数）再 +1 */
    life_cnt_boot_on_por();

    CHECK_EQ(g_life_cnt.boot_cnt, 1U);
    CHECK_EQ(g_life_cnt.ota_cnt, 0U);
    CHECK_EQ(g_life_cnt.app_cnt, 0U);
    CHECK_EQ(g_life_cnt.flags, 0U);
    CHECK_EQ(g_life_cnt.valid, 1U);

    /* 落盘内容自洽：magic 正确、crc == magic..flags 累加和 */
    p = blk();
    CHECK_EQ(p->magic, LIFE_CNT_MAGIC);
    CHECK_EQ(p->boot_cnt, 1U);
    CHECK_EQ(p->crc, calc_crc(p));
    CHECK_EQ(g_mock_program_calls, 1U);
    CHECK_EQ(g_mock_read_calls, 1U);

    /*
     * 已知行为：POR 之后 app 还没跑，expect = boot - ota = 1、app = 0，
     * 所以 mismatch 立刻为 1。只有 life_cnt_app_on_entry() 之后才对得上账。
     */
    CHECK_EQ(g_life_cnt.mismatch, 1U);
}

TEST_CASE(healthy_after_app_entry)
{
    reset_all();

    life_cnt_boot_on_por();     /* boot=1 */
    life_cnt_app_on_entry();    /* app=1, expect=1 → 对账一致 */

    CHECK_EQ(g_life_cnt.boot_cnt, 1U);
    CHECK_EQ(g_life_cnt.ota_cnt, 0U);
    CHECK_EQ(g_life_cnt.app_cnt, 1U);
    CHECK_EQ(g_life_cnt.flags, 0U);
    CHECK_EQ(g_life_cnt.mismatch, 0U);
    CHECK(life_cnt_is_mismatch() == false);
    CHECK_EQ(blk()->app_cnt, 1U);
}

TEST_CASE(ota_counter_increments)
{
    reset_all();
    /* boot=3, ota=1, app=2 → expect=2，构造一个"当前健康"的起点 */
    craft(3U, 1U, 2U, 0U);

    life_cnt_boot_on_ota();     /* ota=2 */

    CHECK_EQ(g_life_cnt.ota_cnt, 2U);
    CHECK_EQ(g_life_cnt.boot_cnt, 3U);
    CHECK_EQ(g_life_cnt.app_cnt, 2U);

    /*
     * 已知行为：ota 自增会让 expect = boot - ota 减 1，而 app_cnt 不变，
     * 所以 ota 记一次之后 mismatch 必然变 1（对账口径本身的定义，
     * 由后续 app_on_entry 或下一次 POR 重新拉平）。
     */
    CHECK_EQ(g_life_cnt.mismatch, 1U);
}

TEST_CASE(mismatch_flag_set_on_bad_reconcile)
{
    reset_all();
    /* boot=5, ota=1 → expect=4；app 只有 2 */
    craft(5U, 1U, 2U, 0U);

    life_cnt_app_on_entry();    /* app=3 != 4 */

    CHECK_EQ(g_life_cnt.app_cnt, 3U);
    CHECK_EQ(g_life_cnt.mismatch, 1U);
    CHECK(life_cnt_is_mismatch() == true);
    CHECK_EQ(g_life_cnt.flags & LIFE_CNT_FLAG_MISMATCH, LIFE_CNT_FLAG_MISMATCH);
    /* flag 会随整块写回 Flash，掉电后仍可诊断 */
    CHECK_EQ(blk()->flags & LIFE_CNT_FLAG_MISMATCH, LIFE_CNT_FLAG_MISMATCH);
    CHECK_EQ(blk()->crc, calc_crc(blk()));
}

TEST_CASE(crc_corrupt_falls_back_to_defaults)
{
    life_cnt_flash_t *p;

    reset_all();
    craft(5U, 1U, 2U, 0U);
    p = blk();
    p->crc = p->crc ^ 0xFFFFFFFFUL;   /* 只坏 crc，magic 仍然正确 */

    life_cnt_boot_on_por();

    /* 加载时校验失败 → 整块退默认值（计数全 0），再 boot+1 */
    CHECK_EQ(g_life_cnt.boot_cnt, 1U);
    CHECK_EQ(g_life_cnt.ota_cnt, 0U);
    CHECK_EQ(g_life_cnt.app_cnt, 0U);
    CHECK_EQ(g_life_cnt.valid, 1U);
    CHECK_EQ(p->magic, LIFE_CNT_MAGIC);
    CHECK_EQ(p->boot_cnt, 1U);
    CHECK_EQ(p->ota_cnt, 0U);
    CHECK_EQ(p->crc, calc_crc(p));
}

TEST_CASE(magic_corrupt_falls_back_to_defaults)
{
    life_cnt_flash_t *p;

    reset_all();
    craft(5U, 1U, 2U, 0U);
    p = blk();
    p->magic = 0xDEADBEEFUL;          /* crc 仍然与旧 magic 匹配，但 magic 错 */

    life_cnt_app_on_entry();

    CHECK_EQ(g_life_cnt.boot_cnt, 0U);
    CHECK_EQ(g_life_cnt.ota_cnt, 0U);
    CHECK_EQ(g_life_cnt.app_cnt, 1U);
    /* 退默认值后 boot=ota=0 → expect=0，而 app 已被 +1，故对账失败 */
    CHECK_EQ(g_life_cnt.mismatch, 1U);
    CHECK_EQ(blk()->magic, LIFE_CNT_MAGIC);
    CHECK_EQ(p->crc, calc_crc(p));
}

TEST_CASE(counter_saturation)
{
    reset_all();

    /* boot 饱和：0xFFFFFFFF 不再自增 */
    craft(0xFFFFFFFFUL, 0U, 0xFFFFFFFFUL, 0U);
    life_cnt_boot_on_por();
    CHECK_EQ(g_life_cnt.boot_cnt, 0xFFFFFFFFUL);
    CHECK_EQ(blk()->boot_cnt, 0xFFFFFFFFUL);

    /* app 饱和 */
    craft(0xFFFFFFFFUL, 0U, 0xFFFFFFFFUL, 0U);
    life_cnt_app_on_entry();
    CHECK_EQ(g_life_cnt.app_cnt, 0xFFFFFFFFUL);

    /* ota 饱和 */
    craft(0xFFFFFFFFUL, 0xFFFFFFFFUL, 0U, 0U);
    life_cnt_boot_on_ota();
    CHECK_EQ(g_life_cnt.ota_cnt, 0xFFFFFFFFUL);

    /* 饱和后不应回绕成 0：上面三个断言已经覆盖，这里再确认 crc 自洽 */
    CHECK_EQ(blk()->crc, calc_crc(blk()));
}

TEST_CASE(store_fail_still_publishes_ram)
{
    life_cnt_flash_t *p;
    uint32_t i;
    int untouched = 1;

    reset_all();
    g_mock_program_fail = 1;

    life_cnt_boot_on_por();

    /* 已知设计：写 Flash 失败不阻止 RAM 视图发布（调用方拿不到返回值） */
    CHECK_EQ(g_mock_program_calls, 1U);
    CHECK_EQ(g_life_cnt.boot_cnt, 1U);
    CHECK_EQ(g_life_cnt.valid, 1U);

    /* Flash 确实没被改动 */
    p = blk();
    CHECK_EQ(p->magic, 0xFFFFFFFFUL);
    for (i = 0U; i < FAKE_FLASH_SIZE; i++) {
        if (g_fake_flash[i] != 0xFFU) {
            untouched = 0;
        }
    }
    CHECK_EQ(untouched, 1);

    g_mock_program_fail = 0;
}

TEST_CASE(rmw_page_boundary)
{
    uint8_t before[FLASH_PAGE_SIZE];
    uint8_t *page = (uint8_t *)g_fake_flash;   /* LIFE_CNT 位于第 0 页 */
    uint32_t i;
    int outside_same = 1;
    int inside_changed = 0;
    life_cnt_flash_t *p;

    /* 结构体布局是测试与固件之间的契约，先钉死 */
    CHECK_EQ(sizeof(life_cnt_flash_t), BLOCK_SIZE);
    CHECK_EQ(offsetof(life_cnt_flash_t, magic), 0U);
    CHECK_EQ(offsetof(life_cnt_flash_t, boot_cnt), 4U);
    CHECK_EQ(offsetof(life_cnt_flash_t, ota_cnt), 8U);
    CHECK_EQ(offsetof(life_cnt_flash_t, app_cnt), 12U);
    CHECK_EQ(offsetof(life_cnt_flash_t, flags), 16U);
    CHECK_EQ(offsetof(life_cnt_flash_t, crc), 20U);

    /* 假 Flash 页首 1 KB 对齐，块在页内偏移 0x240（与真实 0x08005640 一致） */
    CHECK_EQ((uint32_t)(uintptr_t)LIFE_CNT_FLASH_ADDR & 0x3FFUL, LIFE_CNT_OFFSET);
    CHECK_EQ((uintptr_t)page & 0x3FFUL, 0U);

    reset_all();
    for (i = 0U; i < FLASH_PAGE_SIZE; i++) {
        page[i] = (uint8_t)(i * 7U + 3U);   /* 页内填充可辨识的花纹 */
    }
    craft(2U, 1U, 1U, 0U);                 /* 合法块：expect=1=app，健康 */
    memcpy(before, page, sizeof(before));

    life_cnt_boot_on_por();                /* boot: 2 → 3 */
    p = blk();
    CHECK_EQ(p->boot_cnt, 3U);
    CHECK_EQ(p->magic, LIFE_CNT_MAGIC);
    CHECK_EQ(p->crc, calc_crc(p));

    /* 块外 1 字节都不能变（RMW 只改 24 字节） */
    for (i = 0U; i < FLASH_PAGE_SIZE; i++) {
        if ((i >= LIFE_CNT_OFFSET) && (i < (LIFE_CNT_OFFSET + BLOCK_SIZE))) {
            if (page[i] != before[i]) {
                inside_changed = 1;
            }
        } else if (page[i] != before[i]) {
            outside_same = 0;
        }
    }
    CHECK_EQ(outside_same, 1);
    CHECK_EQ(inside_changed, 1);

    /* 只写 1 页，第 1~3 页不受影响 */
    for (i = FLASH_PAGE_SIZE; i < FAKE_FLASH_SIZE; i++) {
        if (g_fake_flash[i] != 0xFFU) {
            outside_same = 0;
        }
    }
    CHECK_EQ(outside_same, 1);
}

TEST_CASE(power_on_u16_saturation)
{
    memset(&g_life_cnt, 0, sizeof(g_life_cnt));

    /* valid == 0 时 get_power_on 返回 0 */
    CHECK_EQ(life_cnt_get_power_on(), 0U);
    CHECK_EQ(life_cnt_get_power_on_u16(), 0U);

    g_life_cnt.valid = 1U;

    g_life_cnt.app_cnt = 0x1234U;
    CHECK_EQ(life_cnt_get_power_on(), 0x1234U);
    CHECK_EQ(life_cnt_get_power_on_u16(), 0x1234U);

    g_life_cnt.app_cnt = 0x10000U;         /* 刚超过 16 位 */
    CHECK_EQ(life_cnt_get_power_on_u16(), 0xFFFFU);

    g_life_cnt.app_cnt = 0xFFFFFFFFU;
    CHECK_EQ(life_cnt_get_power_on(), 0xFFFFFFFFU);
    CHECK_EQ(life_cnt_get_power_on_u16(), 0xFFFFU);
}
