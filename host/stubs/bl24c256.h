#ifndef _BL24C256_H_
#define _BL24C256_H_

/*
 * 桩：app/24CXX/BL24C256.h（注意真实文件名是大写，log_base.c 里
 * #include "bl24c256.h" 是小写。Windows 文件系统不区分大小写所以能编，
 * Ubuntu 上不行 —— 本桩文件名故意用小写，把这条差异抹平）。
 *
 * 真实头会包含 gd32a50x.h / i2c_bus_config.h 并声明 I2C 状态机；
 * 主机侧只需要 EEPROM 访问原语和日志区常量。
 */

#include <stdint.h>
#include <stdbool.h>

/* 日志区地址常量：与 app/24CXX/BL24C256.h 保持一致 */
#define WARNING_LOG_START_ADDR     0x2040
#define WARNING_LOG_END_ADDR       0x6FFF
#define WARNING_LOG_SIZE           (WARNING_LOG_END_ADDR - WARNING_LOG_START_ADDR + 1)

/* log_base.c 依赖的四个 EEPROM 访问函数（实现在 mocks/mock_eeprom.c） */
bool e2p_read(uint16_t mem_address, uint8_t *p_buffer, uint8_t number);
bool e2p_write(uint16_t mem_address, uint8_t *p_buffer, uint8_t number);
bool e2p_write_any_lenth(uint16_t addr, uint8_t *buf, uint16_t len);
bool e2p_read_any_lenth(uint16_t addr, uint8_t *buf, uint16_t len);

#endif /* _BL24C256_H_ */
