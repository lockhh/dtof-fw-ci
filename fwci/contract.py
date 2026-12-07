"""跨工程「契约」：Boot 与 App 对同一批地址、结构、命令码必须说同一套话。

这里只放可被测试直接调用的纯函数，不做 IO、不打印，方便单元测试与被 CLI 复用。
"""

from __future__ import annotations

import hashlib
import re
from dataclasses import dataclass

from . import crc32
from .firmware import Firmware

# CDB 帧：cmd(2) + len(2) + payload(len) + counter(2) + crc32(4)
CDB_FRAME_OVERHEAD = 10
EEPROM_TOTAL_SIZE = 0x10000  # 片外 BL24C256，64KB
EEPROM_HEADER_SPAN = 0x40  # 每个日志区开头 0x40 字节的区头

# 两个工程必须完全一致的宏（名字 → 期望含义）
SHARED_SYMBOLS: tuple[str, ...] = (
    "APP_EXE_FLAG_ADDR",
    "APPLICATIONADDRESS1",
    "APPLICATIONADDRESS2",
    "OTA_OK",
    "OTA_NO_OK",
    "PAGE_SIZE",
    "FLASH_PAGE_SIZE",
    "FLASH_END",
    "DATAFLASH_BASE",
    "DATAFLASH_END",
    "TIMERECORDADDRESS",
    "LIFE_CNT_FLASH_ADDR",
    "LIFE_CNT_MAGIC",
    "LIFE_CNT_FLAG_MISMATCH",
)

# 两工程必须逐字节相同的文件（共用同一份实现，改一处必须改两处）
IDENTICAL_FILES: tuple[tuple[str, str], ...] = (
    ("boot/LOG/life_cnt.h", "app/LOG/life_cnt.h"),
    ("boot/LOG/life_cnt.c", "app/LOG/life_cnt.c"),
)

_INTER_HEADER_RE = re.compile(r"(?:^|/)LOG/log_(?P<name>\w+)_inter\.h$")


@dataclass(frozen=True)
class EepromRegion:
    """一个 EEPROM 日志区（区头 + 环形数据区）。"""

    name: str
    rel: str
    format_version_addr: int
    write_pointer_addr: int
    read_pointer_addr: int
    counter_addr: int
    min_write: int
    max_write: int
    single_log_len: int

    @property
    def data_start(self) -> int:
        return self.min_write

    @property
    def data_end(self) -> int:
        return self.max_write + self.single_log_len - 1

    @property
    def capacity(self) -> int:
        return self.data_end - self.data_start + 1

    @property
    def capacity_entries(self) -> int:
        return self.capacity // self.single_log_len if self.single_log_len else 0

    @property
    def header_len(self) -> int:
        return self.min_write - self.format_version_addr

    def contains(self, addr: int) -> bool:
        return self.format_version_addr <= addr <= self.data_end

    def overlaps(self, other: "EepromRegion") -> bool:
        return self.format_version_addr <= other.data_end and other.format_version_addr <= self.data_end


def eeprom_regions(fw: Firmware) -> list[EepromRegion]:
    """从 App 的 LOG/log_*_inter.h 里解析出所有 EEPROM 日志区。"""
    regions: list[EepromRegion] = []
    for rel in sorted(fw.by_rel):
        match = _INTER_HEADER_RE.search(rel)
        if not match:
            continue
        prefix = match.group("name").upper()  # ALARM / PERF / OP / DEAD
        if prefix == "DEAD":
            # 死机日志的宏名沿用 E2P_DEAD_LOG_*
            names = {k: f"E2P_DEAD_LOG_{k}" for k in
                     ("FORMAT_VERSION_ADDR", "WRITE_POINTER_ADDR", "READ_POINTER_ADDR", "COUNTER_ADDR")}
            names.update({
                "MIN": "MIN_E2P_DEAD_LOG_WRITE",
                "MAX": "MAX_E2P_DEAD_LOG_WRITE",
                "SINGLE": "SINGLE_E2P_DEAD_LOG_LENGTH",
            })
        else:
            names = {k: f"E2P_{prefix}_LOG_{k}" for k in
                     ("FORMAT_VERSION_ADDR", "WRITE_POINTER_ADDR", "READ_POINTER_ADDR", "COUNTER_ADDR")}
            names.update({
                "MIN": f"MIN_E2P_{prefix}_LOG_WRITE",
                "MAX": f"MAX_E2P_{prefix}_LOG_WRITE",
                "SINGLE": f"SINGLE_E2P_{prefix}_LOG_LENGTH",
            })

        values: dict[str, int] = {}
        for key, macro in names.items():
            value = fw.eval_define(macro)
            if isinstance(value, int):
                values[key] = value
        required = {"FORMAT_VERSION_ADDR", "WRITE_POINTER_ADDR", "READ_POINTER_ADDR",
                    "COUNTER_ADDR", "MIN", "MAX", "SINGLE"}
        if not required <= values.keys():
            continue
        regions.append(EepromRegion(
            name=prefix.lower(),
            rel=rel,
            format_version_addr=values["FORMAT_VERSION_ADDR"],
            write_pointer_addr=values["WRITE_POINTER_ADDR"],
            read_pointer_addr=values["READ_POINTER_ADDR"],
            counter_addr=values["COUNTER_ADDR"],
            min_write=values["MIN"],
            max_write=values["MAX"],
            single_log_len=values["SINGLE"],
        ))
    return regions


def eeprom_issues(regions: list[EepromRegion], total: int = EEPROM_TOTAL_SIZE) -> list[str]:
    """日志区布局自检：区头长度、容量整除、互不重叠、不越界。"""
    issues: list[str] = []
    if not regions:
        return ["没有解析到任何 EEPROM 日志区（LOG/log_*_inter.h 缺失或被改名）"]

    for region in regions:
        where = f"{region.name} 区（{region.rel}）"
        if region.header_len != EEPROM_HEADER_SPAN:
            issues.append(
                f"{where} 区头长度 {region.header_len:#x}，期望 {EEPROM_HEADER_SPAN:#x}"
                f"（min_write - format_version_addr）"
            )
        if region.single_log_len <= 0:
            issues.append(f"{where} 单条日志长度非法：{region.single_log_len}")
        elif region.capacity % region.single_log_len:
            issues.append(
                f"{where} 数据区 {region.capacity:#x} 字节不是单条 {region.single_log_len} 字节的整数倍，"
                f"意味着写满时会截断一条"
            )
        if region.data_end >= total:
            issues.append(f"{where} 结束地址 {region.data_end:#06x} 超出 EEPROM 容量 {total:#06x}")
        if region.min_write <= region.max_write and region.max_write >= total:
            issues.append(f"{where} 写指针上界 {region.max_write:#06x} 超出 EEPROM 容量")

    for i, left in enumerate(regions):
        for right in regions[i + 1:]:
            if left.overlaps(right):
                issues.append(
                    f"{left.name} 区（{left.format_version_addr:#06x}-{left.data_end:#06x}）"
                    f" 与 {right.name} 区（{right.format_version_addr:#06x}-{right.data_end:#06x}）重叠"
                )
    return issues


def shared_symbol_drift(fw: Firmware, names: tuple[str, ...] = SHARED_SYMBOLS) -> list[str]:
    """同名宏在两个工程里值不一致（或只在一个工程里定义）。"""
    issues: list[str] = []
    for name in names:
        definitions = fw.defines_named(name)
        if not definitions:
            issues.append(f"{name} 在两个工程里都没有定义")
            continue
        by_project: dict[str, list[int | None]] = {}
        for definition in definitions:
            project = definition.rel.split("/", 1)[0]
            by_project.setdefault(project, []).append(fw.eval_define_in(project, name))
        if len(by_project) < 2:
            project = next(iter(by_project))
            issues.append(f"{name} 只在 {project} 工程里有定义，另一个工程看不到同一份约定")
            continue
        values = {p: sorted({v for v in vals if v is not None}) for p, vals in by_project.items()}
        flat = {v for vals in values.values() for v in vals}
        if len(flat) > 1:
            detail = "，".join(f"{p}={list(v)}" for p, v in values.items())
            issues.append(f"{name} 在两个工程里取值不同：{detail}")
    return issues


def identical_file_drift(fw: Firmware, pairs: tuple[tuple[str, str], ...] = IDENTICAL_FILES) -> list[str]:
    """本应完全相同的文件出现了差异。"""
    issues: list[str] = []
    for left_rel, right_rel in pairs:
        left = fw.by_rel.get(left_rel)
        right = fw.by_rel.get(right_rel)
        if left is None or right is None:
            missing = left_rel if left is None else right_rel
            issues.append(f"缺少文件 {missing}，无法比较 {left_rel} 与 {right_rel}")
            continue
        left_digest = hashlib.sha256(left.text.encode("utf-8")).hexdigest()
        right_digest = hashlib.sha256(right.text.encode("utf-8")).hexdigest()
        if left_digest != right_digest:
            issues.append(f"{left_rel} 与 {right_rel} 内容不一致（sha256 不同），两份拷贝已经漂移")
    return issues


def error_code_drift(fw: Firmware) -> list[str]:
    """CDB 错误码表两个工程必须一致，否则上位机会把同一个码解释成两件事。"""
    issues: list[str] = []
    table: dict[str, dict[str, int | None]] = {}
    for definition in fw.defines:
        if not definition.name.startswith("CDB_ERR_"):
            continue
        project = definition.rel.split("/", 1)[0]
        table.setdefault(definition.name, {})[project] = fw.eval_define(definition.name)
    if not table:
        return ["两个工程里都没有 CDB_ERR_* 错误码定义"]
    for name, values in sorted(table.items()):
        if len(values) < 2:
            issues.append(f"{name} 只在 {'、'.join(values)} 里定义")
            continue
        if len(set(values.values())) > 1:
            issues.append(f"{name} 取值不同：{values}")
    return issues


def build_cdb_frame(cmd: int, payload: bytes = b"", counter: int = 0) -> bytes:
    """按 CDB 规范拼一帧：cmd(2 BE) + len(2 BE) + payload + counter(2 BE) + crc32(4 BE)。"""
    if not 0 <= cmd <= 0xFFFF:
        raise ValueError("cmd 必须是 16 位")
    if not 0 <= counter <= 0xFFFF:
        raise ValueError("counter 必须是 16 位")
    body = (
        cmd.to_bytes(2, "big")
        + len(payload).to_bytes(2, "big")
        + payload
        + counter.to_bytes(2, "big")
    )
    return body + crc32.crc32(body).to_bytes(4, "big")


def parse_cdb_frame(frame: bytes) -> dict[str, object] | None:
    """解析一帧；长度或 CRC 不对返回 None。"""
    if len(frame) < CDB_FRAME_OVERHEAD:
        return None
    cmd = int.from_bytes(frame[0:2], "big")
    length = int.from_bytes(frame[2:4], "big")
    if len(frame) != length + CDB_FRAME_OVERHEAD:
        return None
    body, digest = frame[:-4], int.from_bytes(frame[-4:], "big")
    if crc32.crc32(body) != digest:
        return None
    return {
        "cmd": cmd,
        "length": length,
        "payload": frame[4:4 + length],
        "counter": int.from_bytes(frame[4 + length:6 + length], "big"),
        "crc32": digest,
    }
