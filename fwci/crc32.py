"""CRC-32 —— 与固件 `dtof_cal_crc32()` 逐位对齐的实现。

**这不是标准 CRC-32。** 固件 `boot/24CXX/cdb_crc_32.c` 用的是反射多项式
`0xC8DF352F`（正常式 `0x1F4ACFB13`，即源码注释里那个 `0x1F4ACFB13`），
而标准 CRC-32 用的是 `0xEDB88320`。两者对同一段数据算出来的值不同：

    b"123456789"  ->  固件 0x1697D06A   /   标准 0xCBF43926

本模块按固件算法实现，所以 CDB 帧尾、OTA 包头、日志记录等所有校验
都能和板上跑出来的值对上。若将来固件改成标准 CRC-32，
把 `POLY_REFLECTED` 换成 `0xEDB88320` 即可，其余逻辑不用动。
"""

from __future__ import annotations

POLY_REFLECTED = 0xC8DF352F  # 固件实际使用的反射多项式
POLY_NORMAL = 0x1F4ACFB1  # 正常式（少写一位：完整式是 0x1F4ACFB13）
INIT = 0xFFFFFFFF
XOROUT = 0xFFFFFFFF


def _build_table(poly: int = POLY_REFLECTED) -> list[int]:
    """按反射多项式生成 256 项查表，与固件里的常量表逐项一致。"""
    table: list[int] = []
    for index in range(256):
        value = index
        for _ in range(8):
            value = (value >> 1) ^ poly if value & 1 else value >> 1
        table.append(value & 0xFFFFFFFF)
    return table


TABLE = _build_table()


def crc32(data: bytes, crc: int = INIT) -> int:
    """分段计算：`crc32(chunk2, crc32(chunk1))` 与一次算完等价（不含最终异或）。"""
    value = crc
    for byte in data:
        value = TABLE[(value ^ byte) & 0xFF] ^ (value >> 8)
    return value & 0xFFFFFFFF


def dtof_crc32(data: bytes) -> int:
    """固件 `dtof_cal_crc32()` 最终写进 `*crc_value` 的值（含 `~crc`）。"""
    return crc32(data) ^ XOROUT


def verify(data: bytes, expected: int) -> bool:
    return dtof_crc32(data) == expected
