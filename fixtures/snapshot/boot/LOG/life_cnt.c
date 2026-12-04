#include "life_cnt.h"
#include "bootloader.h"
#include <string.h>

life_cnt_ram_t g_life_cnt = {0};

static uint32_t life_cnt_calc_crc(const life_cnt_flash_t *p)
{
    const uint32_t *w = (const uint32_t *)p;
    uint32_t s = 0U;
    uint32_t i;

    /* magic..flags 共 5 个字 */
    for(i = 0U; i < 5U; i++) {
        s += w[i];
    }
    return s;
}

static void life_cnt_defaults(life_cnt_flash_t *p)
{
    memset(p, 0, sizeof(*p));
    p->magic = LIFE_CNT_MAGIC;
    p->crc = life_cnt_calc_crc(p);
}

static void life_cnt_load_flash(life_cnt_flash_t *out)
{
    memcpy(out, (const void *)LIFE_CNT_FLASH_ADDR, sizeof(*out));
    if((out->magic != LIFE_CNT_MAGIC) || (out->crc != life_cnt_calc_crc(out))) {
        life_cnt_defaults(out);
    }
}

/** 同页 RMW 一次写完整块，避免逐字 flash_write_4_byte 反复擦页 */
static uint8_t life_cnt_store_flash(const life_cnt_flash_t *in)
{
    uint8_t page_buf[FLASH_PAGE_SIZE];
    uint32_t page = flash_page_head(LIFE_CNT_FLASH_ADDR);
    uint32_t off;
    life_cnt_flash_t tmp;

    if(page == 0U) {
        return 0U;
    }

    tmp = *in;
    tmp.magic = LIFE_CNT_MAGIC;
    tmp.crc = life_cnt_calc_crc(&tmp);

    flash_read_1k_and_erase_uint8(page, page_buf);
    off = LIFE_CNT_FLASH_ADDR - page;
    if((off + sizeof(tmp)) > FLASH_PAGE_SIZE) {
        return 0U;
    }
    memcpy(&page_buf[off], &tmp, sizeof(tmp));
    if(program_flash_1k(page, page_buf) != FMC_READY) {
        return 0U;
    }
    return 1U;
}

static void life_cnt_publish(const life_cnt_flash_t *p)
{
    uint32_t expect;

    g_life_cnt.boot_cnt = p->boot_cnt;
    g_life_cnt.ota_cnt = p->ota_cnt;
    g_life_cnt.app_cnt = p->app_cnt;
    g_life_cnt.flags = p->flags;
    g_life_cnt.valid = 1U;

    expect = (p->boot_cnt >= p->ota_cnt) ? (p->boot_cnt - p->ota_cnt) : 0U;
    g_life_cnt.mismatch = (p->app_cnt != expect) ? 1U : 0U;
}

void life_cnt_app_on_entry(void)
{
    life_cnt_flash_t blk;
    uint32_t expect;

    life_cnt_load_flash(&blk);
    if(blk.app_cnt != 0xFFFFFFFFUL) {
        blk.app_cnt++;
    }
    expect = (blk.boot_cnt >= blk.ota_cnt) ? (blk.boot_cnt - blk.ota_cnt) : 0U;
    if(blk.app_cnt != expect) {
        blk.flags |= LIFE_CNT_FLAG_MISMATCH;
    }
    (void)life_cnt_store_flash(&blk);
    life_cnt_publish(&blk);
}

void life_cnt_boot_on_por(void)
{
    life_cnt_flash_t blk;

    life_cnt_load_flash(&blk);
    if(blk.boot_cnt != 0xFFFFFFFFUL) {
        blk.boot_cnt++;
    }
    (void)life_cnt_store_flash(&blk);
    life_cnt_publish(&blk);
}

void life_cnt_boot_on_ota(void)
{
    life_cnt_flash_t blk;

    life_cnt_load_flash(&blk);
    if(blk.ota_cnt != 0xFFFFFFFFUL) {
        blk.ota_cnt++;
    }
    (void)life_cnt_store_flash(&blk);
    life_cnt_publish(&blk);
}

uint32_t life_cnt_get_power_on(void)
{
    return g_life_cnt.valid ? g_life_cnt.app_cnt : 0U;
}

uint16_t life_cnt_get_power_on_u16(void)
{
    uint32_t v = life_cnt_get_power_on();
    return (v > 0xFFFFUL) ? 0xFFFFU : (uint16_t)v;
}

bool life_cnt_is_mismatch(void)
{
    return (g_life_cnt.valid != 0U) && (g_life_cnt.mismatch != 0U);
}
