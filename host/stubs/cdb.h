#ifndef CDB_H
#define CDB_H

/*
 * 桩：24CXX/cdb.h 的极小子集。
 *
 * 真实 cdb.h 里塞了整套 CDB 协议声明并包含 gd32a50x.h / i2c.h 等，
 * 主机测试只需要 CRC 函数的原型和基础整型。
 */

#include <stdint.h>
#include <stddef.h>

/* CRC32（24CXX/cdb_crc_32.c）：成功返回 1 并写 *crc_value，失败返回 0 */
uint32_t dtof_cal_crc32(const uint8_t *data, uint32_t length, uint32_t *crc_value);

#endif /* CDB_H */
