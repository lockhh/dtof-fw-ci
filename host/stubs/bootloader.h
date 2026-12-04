#ifndef BOOTLOADER_H
#define BOOTLOADER_H

/*
 * 桩：boot/24CXX/bootloader.h 中 life_cnt.c 用到的部分。
 *
 * 真实 bootloader.h 依赖 gd32a50x.h 的 fmc_state_enum / 寄存器定义，
 * 并声明一堆 OTA、跳转、整片擦写接口。这里只保留：
 *   - FLASH_PAGE_SIZE
 *   - fmc_state_enum + FMC_READY
 *   - life_cnt.c 调用的三个 Flash 访问原语
 *   - 假 Flash 数组（由 mocks/mock_flash.c 实现）
 *
 * 注意：真实工程里 flash_page_head 返回"页首绝对地址"，主机上映射到
 * g_fake_flash 内部；两者语义一致（1 KB 对齐）。
 */

#include <stdint.h>
#include "gd32a50x.h"

#define FLASH_PAGE_SIZE  0x400UL   /* 1 KB，与真实 bootloader.h 一致 */

/* 真实定义在 gd32a50x_fmc.h，FMC_READY == 0 */
typedef enum {
    FMC_READY = 0,
    FMC_ERROR = 1
} fmc_state_enum;

/* 假 Flash 容量：4 页，足够容纳 LIFE_CNT 所在页与前后哨兵区 */
#define FAKE_FLASH_SIZE  4096

extern uint8_t g_fake_flash[FAKE_FLASH_SIZE];

/* life_cnt.c 依赖的三个原语 */
uint32_t flash_page_head(uint32_t addr);
uint8_t  flash_read_1k_and_erase_uint8(uint32_t start_addr, uint8_t *buf);
fmc_state_enum program_flash_1k(uint32_t start_addr, uint8_t *p_data);

#endif /* BOOTLOADER_H */
