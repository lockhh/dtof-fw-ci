/*
 * EEPROM 环形日志框架（app/LOG/log_base.c）行为测试
 * =================================================
 * 参数取真实产品值（见 app/24CXX/BL24C256.h 与调用方）：
 *   min_write=0x2040  max_write=0x6FFF  end_addr=0x6FFF
 *   header_len=0x40   single_log_len=32  upload_log_len=32
 * 环大小 ring_size = end_addr - min_write + 1 = 0x4FC0。
 *
 * 假 EEPROM：mocks/mock_eeprom.c 的 64 KB 数组，全 0xFF 表示"从未写过"。
 * EEPROM 里的写指针字段放在 addr 0x0002（真实布局里它就在 0x0000 起的头内，
 * 这里用 0x0002 便于测试单独读写）。
 */

#define TF_MODULE "log_base"
#include "test_framework.h"

#include "log_base.h"
#include "bl24c256.h"
#include "mock_eeprom.h"

#define FMT_ADDR          0x0000U
#define WR_PTR_ADDR       0x0002U
#define MIN_WRITE         0x2040U
#define MAX_WRITE         0x6FFFU
#define END_ADDR          0x6FFFU
#define HEADER_LEN        0x40U
#define REC_LEN           32U
#define UPLOAD_LEN        32U

/* 环大小：0x6FFF - 0x2040 + 1 */
#define RING_SIZE         (END_ADDR - MIN_WRITE + 1U)

static log_ctrl_t make_ctrl(void)
{
    log_ctrl_t c;

    c.format_version_addr = FMT_ADDR;
    c.write_pointer_addr = WR_PTR_ADDR;
    c.min_write = MIN_WRITE;
    c.max_write = MAX_WRITE;
    c.single_log_len = REC_LEN;
    c.header_len = HEADER_LEN;
    c.end_addr = END_ADDR;
    c.upload_log_len = UPLOAD_LEN;
    return c;
}

static void fill_eeprom(uint16_t addr, uint8_t seed, uint16_t len)
{
    uint16_t i;

    for (i = 0U; i < len; i++) {
        g_fake_eeprom[(uint16_t)(addr + i)] = (uint8_t)(seed + (uint8_t)i);
    }
}

static int eeprom_equals(uint16_t addr, const uint8_t *data, uint16_t len)
{
    return (memcmp(&g_fake_eeprom[addr], data, (size_t)len) == 0) ? 1 : 0;
}

/* ------------------------------------------------------------------ */

TEST_CASE(header_init_out_of_range_high)
{
    log_ctrl_t c = make_ctrl();
    uint8_t header[HEADER_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < HEADER_LEN; i++) {
        header[i] = (uint8_t)(0xA0U + i);
    }
    /* 0xFFFF > max_write：越界，必须重写头并返回 min_write */
    mock_eeprom_put_u16(WR_PTR_ADDR, 0xFFFFU);

    CHECK_EQ(log_header_init(&c, header, HEADER_LEN), MIN_WRITE);
    CHECK_EQ(g_mock_e2p_write_calls, 1U);
    CHECK_EQ(eeprom_equals(FMT_ADDR, header, HEADER_LEN), 1);
}

TEST_CASE(header_init_out_of_range_low)
{
    log_ctrl_t c = make_ctrl();
    uint8_t header[HEADER_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < HEADER_LEN; i++) {
        header[i] = (uint8_t)(0x50U + i);
    }
    /* 0x1000 < min_write：同样视为无效指针 */
    mock_eeprom_put_u16(WR_PTR_ADDR, 0x1000U);

    CHECK_EQ(log_header_init(&c, header, HEADER_LEN), MIN_WRITE);
    CHECK_EQ(g_mock_e2p_write_calls, 1U);
    CHECK_EQ(eeprom_equals(FMT_ADDR, header, HEADER_LEN), 1);
}

TEST_CASE(header_init_valid_pointer)
{
    log_ctrl_t c = make_ctrl();
    uint8_t header[HEADER_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < HEADER_LEN; i++) {
        header[i] = 0x5AU;
    }
    mock_eeprom_put_u16(WR_PTR_ADDR, 0x2200U);

    /* 合法指针原样返回，不重写头 */
    CHECK_EQ(log_header_init(&c, header, HEADER_LEN), 0x2200U);
    CHECK_EQ(g_mock_e2p_write_calls, 0U);
    CHECK_EQ(g_fake_eeprom[FMT_ADDR], 0xFFU);
}

TEST_CASE(header_init_boundaries)
{
    log_ctrl_t c = make_ctrl();
    uint8_t header[HEADER_LEN];

    memset(header, 0, sizeof(header));

    /* 恰好 == max_write 与 == min_write 都属于合法区间（闭区间） */
    mock_eeprom_reset();
    mock_eeprom_put_u16(WR_PTR_ADDR, MAX_WRITE);
    CHECK_EQ(log_header_init(&c, header, HEADER_LEN), MAX_WRITE);

    mock_eeprom_put_u16(WR_PTR_ADDR, MIN_WRITE);
    CHECK_EQ(log_header_init(&c, header, HEADER_LEN), MIN_WRITE);
    CHECK_EQ(g_mock_e2p_write_calls, 0U);
}

TEST_CASE(verify_align_down)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < REC_LEN; i++) {
        buf[i] = (uint8_t)(0x10U + i);
    }

    /* 0x2065: offset=0x2025, 0x2025 % 32 = 5 → 向下对齐到 0x2060 */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x2065U, buf, REC_LEN), 0x2080U);
    CHECK_EQ(eeprom_equals(0x2060U, buf, REC_LEN), 1);

    /* 指针落在头内（0x30 < header_len）：offset 记 0，范围检查后回到环首 */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x0030U, buf, REC_LEN), 0x2060U);
    CHECK_EQ(eeprom_equals(MIN_WRITE, buf, REC_LEN), 1);
}

TEST_CASE(write_success_advances_pointer)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < REC_LEN; i++) {
        buf[i] = (uint8_t)(0xE0U ^ i);
    }

    CHECK_EQ(log_ring_write_by_addr(&c, 0x2100U, buf, REC_LEN), 0x2120U);
    CHECK_EQ(eeprom_equals(0x2100U, buf, REC_LEN), 1);
    CHECK_EQ(g_mock_e2p_write_calls, 1U);
    CHECK_EQ(g_mock_e2p_bytes_written, REC_LEN);
}

TEST_CASE(write_fail_keeps_pointer)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];

    memset(buf, 0x77, sizeof(buf));
    mock_eeprom_reset();
    g_mock_e2p_write_fail = 1;

    /* 写 EEPROM 失败：指针必须原样返回，且 EEPROM 未被修改 */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x2100U, buf, REC_LEN), 0x2100U);
    CHECK_EQ(g_mock_e2p_write_calls, 1U);
    CHECK_EQ(g_fake_eeprom[0x2100U], 0xFFU);

    g_mock_e2p_write_fail = 0;
}

TEST_CASE(rollover_to_min_write)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];

    memset(buf, 0x33, sizeof(buf));
    mock_eeprom_reset();

    /* 指针 == max_write + single_log_len (0x701F)：判定为已到环尾，回卷 */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x701FU, buf, REC_LEN), 0x2060U);
    CHECK_EQ(eeprom_equals(MIN_WRITE, buf, REC_LEN), 1);

    /* 更靠后的 0x7020 同样回卷 */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x7020U, buf, REC_LEN), 0x2060U);
    CHECK_EQ(eeprom_equals(MIN_WRITE, buf, REC_LEN), 1);

    /*
     * 已知行为：0x6FFF 未达到 0x701F 的阈值，只做"向下对齐"→0x6FE0，
     * 写入后指针 0x7000（越过 max_write 一个记录宽）。
     * 这是 log_write_pointer_verify 的既有口径：环尾按
     * max_write + single_log_len 判断，而不是按 max_write。
     */
    CHECK_EQ(log_ring_write_by_addr(&c, 0x6FFFU, buf, REC_LEN), 0x7000U);
    CHECK_EQ(eeprom_equals(0x6FE0U, buf, REC_LEN), 1);
}

TEST_CASE(ring_write_saves_pointer)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < REC_LEN; i++) {
        buf[i] = (uint8_t)(0x80U + i);
    }
    mock_eeprom_put_u16(WR_PTR_ADDR, 0x2200U);

    /* 一次数据写 + 一次指针落盘 = 2 次写 */
    CHECK_EQ(log_ring_write(&c, buf, REC_LEN), 0x2220U);
    CHECK_EQ(g_mock_e2p_write_calls, 2U);
    CHECK_EQ(eeprom_equals(0x2200U, buf, REC_LEN), 1);
    CHECK_EQ(mock_eeprom_get_u16(WR_PTR_ADDR), 0x2220U);
}

TEST_CASE(read_cross_ring_end)
{
    log_ctrl_t c = make_ctrl();
    uint8_t expect[REC_LEN];
    uint8_t got[REC_LEN];

    mock_eeprom_reset();
    /* 环尾 16 字节 + 环首 16 字节，读一次 32 字节必须拼接正确 */
    fill_eeprom(END_ADDR - 15U, 0xA0U, 16U);
    fill_eeprom(MIN_WRITE, 0xB0U, 16U);

    memset(expect, 0, sizeof(expect));
    memcpy(expect, &g_fake_eeprom[END_ADDR - 15U], 16U);
    memcpy(&expect[16], &g_fake_eeprom[MIN_WRITE], 16U);

    CHECK(log_read_any_length(&c, END_ADDR - 15U, got, REC_LEN) == true);
    CHECK_EQ(memcmp(got, expect, sizeof(expect)), 0);
}

TEST_CASE(read_below_min_fails)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];

    mock_eeprom_reset();
    CHECK(log_read_any_length(&c, MIN_WRITE - 1U, buf, REC_LEN) == false);
    CHECK(log_read_any_length(&c, 0x0000U, buf, REC_LEN) == false);
}

TEST_CASE(read_folds_high_address)
{
    log_ctrl_t c = make_ctrl();
    uint8_t expected[REC_LEN];
    uint8_t got[REC_LEN];

    mock_eeprom_reset();
    fill_eeprom(MIN_WRITE, 0x11U, REC_LEN);
    memcpy(expected, &g_fake_eeprom[MIN_WRITE], REC_LEN);

    /* 逻辑地址 == min_write + ring_size，读函数应先折回环内再读 */
    CHECK(log_read_any_length(&c, MIN_WRITE + RING_SIZE, got, REC_LEN) == true);
    CHECK_EQ(memcmp(got, expected, sizeof(expected)), 0);
}

TEST_CASE(read_failure_propagates)
{
    log_ctrl_t c = make_ctrl();
    uint8_t buf[REC_LEN];

    mock_eeprom_reset();
    g_mock_e2p_read_fail = 1;

    CHECK(log_read_any_length(&c, MIN_WRITE, buf, REC_LEN) == false);

    g_mock_e2p_read_fail = 0;
}

TEST_CASE(upload_addr_empty_window)
{
    log_ctrl_t c = make_ctrl();

    /* 全 0xFF：环尾仍是 0xFF，且只填了 1 个记录（<= upload_log_len） */
    mock_eeprom_reset();
    CHECK_EQ(get_log_upload_addr_ex(&c, MIN_WRITE + REC_LEN), MIN_WRITE);

    /* 指针恰好是 min_write（filled=0）也走同一分支 */
    CHECK_EQ(get_log_upload_addr_ex(&c, MIN_WRITE), MIN_WRITE);
}

TEST_CASE(upload_addr_filled_window)
{
    log_ctrl_t c = make_ctrl();

    /*
     * 环尾仍为 0xFF，但 filled = 0x2100-0x2040 = 0xC0 > 32：
     * 说明已经写超过一个上传窗口，返回 next_write - upload_log_len。
     */
    mock_eeprom_reset();
    CHECK_EQ(get_log_upload_addr_ex(&c, 0x2100U), 0x2100U - UPLOAD_LEN);
}

TEST_CASE(upload_addr_wrap_window)
{
    log_ctrl_t c = make_ctrl();

    mock_eeprom_reset();
    /*
     * 实现（log_base.c:127）peek 的是"最后一个上传窗口的起始字节"
     * tail_addr = end_addr + 1 - upload_log_len = 0x6FE0，不是环尾 0x6FFF。
     * 这里把该字节写成非 0xFF，表示环已经绕过一圈、老数据覆盖到这里。
     * next_write = min_write（刚绕回区首），往前一个窗口会跨过区首，
     * 于是 + ring_size 折回：0x2040 - 0x20 + 0x4FC0 = 0x6FE0。
     */
    g_fake_eeprom[END_ADDR + 1U - UPLOAD_LEN] = 0x00U;

    CHECK_EQ(get_log_upload_addr_ex(&c, MIN_WRITE), MIN_WRITE + RING_SIZE - UPLOAD_LEN);
}

TEST_CASE(upload_addr_always_in_range)
{
    log_ctrl_t c = make_ctrl();
    static const uint16_t pointers[] = {
        MIN_WRITE, MIN_WRITE + REC_LEN, 0x3000U, 0x6FE0U,
        0x6FFFU, 0x7000U, 0x701FU, 0x7020U, 0xFFFFU
    };
    uint32_t i;

    mock_eeprom_reset();
    for (i = 0U; i < (uint32_t)(sizeof(pointers) / sizeof(pointers[0])); i++) {
        uint16_t out = get_log_upload_addr_ex(&c, pointers[i]);

        CHECK(out >= MIN_WRITE);
        CHECK(out <= END_ADDR);
    }

    /* 环尾窗口已被写过时同样不能越界（走回卷分支） */
    g_fake_eeprom[END_ADDR + 1U - UPLOAD_LEN] = 0x00U;
    for (i = 0U; i < (uint32_t)(sizeof(pointers) / sizeof(pointers[0])); i++) {
        uint16_t out = get_log_upload_addr_ex(&c, pointers[i]);

        CHECK(out >= MIN_WRITE);
        CHECK(out <= END_ADDR);
    }
}
