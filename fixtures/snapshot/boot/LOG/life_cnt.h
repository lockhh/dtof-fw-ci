#ifndef __LIFE_CNT_H__
#define __LIFE_CNT_H__

#include <stdint.h>
#include <stdbool.h>

/**
 * Flash 生命周期三计数（App / Boot / 拓展 Boot 共用同一地址）。
 *
 * 布局 @ 0x08005640（与 0x5520 SG 升级触发同属 1KB 页 0x5400~0x57FF，
 * 写入走整页 RMW，勿在升级写同页过程中并发调用）。
 *
 * | offset | 字段     | 说明 |
 * |--------|----------|------|
 * | 0      | magic    | LIFE_CNT_MAGIC |
 * | 4      | boot_cnt | 进入 Boot（含拓展 Boot）次数 |
 * | 8      | ota_cnt  | 因升级进入 Boot 次数 |
 * | 12     | app_cnt  | 成功进入 App 次数 = 上电/会话次数 |
 * | 16     | flags    | bit0=对账失败曾发生 |
 * | 20     | crc      | 对 magic..flags 的累加和 |
 *
 * 对账：健康时应 app_cnt == boot_cnt - ota_cnt（允许首次全 0）。
 *
 * 计数分工（同一次复位只计一次 boot）：
 * - 主 Boot：跳 App → por；跳拓展 Boot → 不计；自刷(0x0) → por+ota
 * - 拓展 Boot：入口 por+ota（进拓展 Boot 即升级会话）
 * - App：仅 life_cnt_app_on_entry()
 */


#define LIFE_CNT_FLASH_ADDR          (0x08005640UL)
#define LIFE_CNT_MAGIC               (0x4C494645UL) /* 'LIFE' */

#define LIFE_CNT_FLAG_MISMATCH       (1UL << 0)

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

/** App 启动：读 Flash → app_cnt++ → 回写 → 刷新 g_life_cnt */
void life_cnt_app_on_entry(void);

/** Boot/拓展 Boot：每次进入 Boot 计一次（POR 或复位进 Boot） */
void life_cnt_boot_on_por(void);

/** Boot/拓展 Boot：本次因升级进入 Boot 时再计 ota（在 por 之后调用） */
void life_cnt_boot_on_ota(void);

/** 写日志用：上电次数 = app_cnt；无效时返回 0 */
uint32_t life_cnt_get_power_on(void);

/** 操作日志槽仅多 2B：返回饱和到 uint16 的 app_cnt */
uint16_t life_cnt_get_power_on_u16(void);

bool life_cnt_is_mismatch(void);

#endif
