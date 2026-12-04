/*
 * CRC32（boot/24CXX/cdb_crc_32.c）行为测试
 * =========================================
 * 被测函数：uint32_t dtof_cal_crc32(const uint8_t *data, uint32_t length,
 *                                    uint32_t *crc_value)
 *   - 成功返回 1 并写 *crc_value = ~crc
 *   - data / crc_value 任一为 NULL 返回 0，且不写 *crc_value
 *
 * 【重要】这不是标准 CRC-32（ISO-HDLC）：
 * 表值由反射多项式 0xC8DF352F 生成（对应正常多项式 0x1F4ACFB13，
 * 恰好是源码第 9 行乱码注释里那个数），而标准 CRC-32 是 0x04C11DB7。
 * 因此 "123456789" 的校验值是 0x1697D06A 而不是 0xCBF43926。
 * 断言按真实实现取值，详见 host/README.md「已知行为」。
 */

#define TF_MODULE "crc32"
#include "test_framework.h"

#include "cdb.h"

/* 源码用 0xFFFFFFFF 作为初值、结果取反，故空输入的输出恒为 0 */
#define CRC_EMPTY_RESULT   0x00000000UL

TEST_CASE(null_data)
{
    uint32_t crc = 0xA5A5A5A5UL;

    /* data 为 NULL：返回 FAILURE，且 *crc_value 必须原封不动 */
    CHECK_EQ(dtof_cal_crc32(NULL, 4U, &crc), 0U);
    CHECK_EQ(crc, 0xA5A5A5A5UL);
}

TEST_CASE(null_crc_out)
{
    static const uint8_t data[4] = { 0x01U, 0x02U, 0x03U, 0x04U };

    /* crc_value 为 NULL：只判空，不解引用，不能崩 */
    CHECK_EQ(dtof_cal_crc32(data, 4U, NULL), 0U);
}

TEST_CASE(null_both)
{
    CHECK_EQ(dtof_cal_crc32(NULL, 0U, NULL), 0U);
}

TEST_CASE(check_vector_123456789)
{
    static const uint8_t data[] = "123456789";   /* 9 字节，不含结尾 '\0' */
    uint32_t crc = 0U;

    CHECK_EQ(dtof_cal_crc32(data, 9U, &crc), 1U);
    /* 非标准多项式 0x1F4ACFB13 下的真实校验值（不是 0xCBF43926） */
    CHECK_EQ(crc, 0x1697D06AUL);
}

TEST_CASE(check_vector_extra)
{
    /* 两个额外的回归锚点，用真实实现锁定表的生成方式 */
    static const uint8_t a[] = "a";
    static const uint8_t abc[] = "abc";
    uint32_t crc = 0U;

    CHECK_EQ(dtof_cal_crc32(a, 1U, &crc), 1U);
    CHECK_EQ(crc, 0xAA7B2B08UL);

    crc = 0U;
    CHECK_EQ(dtof_cal_crc32(abc, 3U, &crc), 1U);
    CHECK_EQ(crc, 0xEBE963C8UL);
}

TEST_CASE(empty_input)
{
    static const uint8_t data[1] = { 0x00U };
    uint32_t crc = 0xDEADBEEFUL;   /* 哨兵：证明函数确实写了输出 */

    /* length == 0：循环不执行，*crc_value = ~0xFFFFFFFF = 0 */
    CHECK_EQ(dtof_cal_crc32(data, 0U, &crc), 1U);
    CHECK_EQ(crc, CRC_EMPTY_RESULT);
}

TEST_CASE(determinism)
{
    static const uint8_t buf_a[16] = {
        0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U,
        0x88U, 0x99U, 0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU, 0xFFU
    };
    static const uint8_t buf_b[16] = {
        0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U,
        0x88U, 0x99U, 0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU, 0xFFU
    };
    uint32_t crc1 = 0U;
    uint32_t crc2 = 0U;
    uint32_t crc3 = 0U;

    /* 同输入 → 同输出（无隐藏状态，可重入） */
    CHECK_EQ(dtof_cal_crc32(buf_a, 16U, &crc1), 1U);
    CHECK_EQ(dtof_cal_crc32(buf_a, 16U, &crc2), 1U);
    CHECK_EQ(dtof_cal_crc32(buf_b, 16U, &crc3), 1U);
    CHECK_EQ(crc1, crc2);
    CHECK_EQ(crc1, crc3);
}

TEST_CASE(bit_flip_avalanche)
{
    static const uint8_t base[16] = {
        0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U,
        0x88U, 0x99U, 0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU, 0xFFU
    };
    uint8_t mutated[16];
    uint32_t base_crc = 0U;
    uint32_t flipped_crc = 0U;
    uint32_t bit;
    int changed = 0;

    CHECK_EQ(dtof_cal_crc32(base, 16U, &base_crc), 1U);

    /* 逐位翻转首字节与末字节：任意单比特变化都必须改变结果 */
    for (bit = 0U; bit < 8U; bit++) {
        memcpy(mutated, base, sizeof(mutated));
        mutated[0] = (uint8_t)(mutated[0] ^ (uint8_t)(1U << bit));
        CHECK_EQ(dtof_cal_crc32(mutated, 16U, &flipped_crc), 1U);
        if (flipped_crc != base_crc) {
            changed++;
        }

        memcpy(mutated, base, sizeof(mutated));
        mutated[15] = (uint8_t)(mutated[15] ^ (uint8_t)(1U << bit));
        CHECK_EQ(dtof_cal_crc32(mutated, 16U, &flipped_crc), 1U);
        if (flipped_crc != base_crc) {
            changed++;
        }
    }
    /* 16 次翻转必须全部改变结果（初检，不是完整的雪崩/汉明距离测试） */
    CHECK_EQ(changed, 16);
}
