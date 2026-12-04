"""闪存分区表 —— 与 Boot / App 的宏定义对齐的唯一地址真相。"""

from __future__ import annotations

from dataclasses import dataclass

from .firmware import Firmware, eval_expression

# 名字, 起始（含）, 结束（不含）, 用途
REGIONS: tuple[tuple[str, int, int, str], ...] = (
    ("MAIN_BOOT", 0x08000000, 0x08005000, "主 Boot（boot.bin）"),
    ("CONFIG_PAGE", 0x08005000, 0x08005400, "产线参数页（从机地址/WAIR_TIME）"),
    ("FLAG_PAGE", 0x08005400, 0x08005800, "启动标志 + 寿命计数"),
    ("OTA_HEADER", 0x08005800, 0x08006000, "OTA 包头 + 错误记录区"),
    ("APP1", 0x08006000, 0x08023000, "本板 App（商用区）"),
    ("EXT_BOOT", 0x08023000, 0x08028000, "拓展 Boot（20KB）"),
    ("SPAD_CACHE", 0x08028000, 0x08040000, "对端 SPAD 固件缓存（96KB）"),
    ("DATAFLASH", 0x08800000, 0x08810000, "片内 DataFlash（64KB）"),
)


@dataclass(frozen=True)
class Region:
    name: str
    start: int
    end: int  # 不含
    note: str = ""

    @property
    def size(self) -> int:
        return self.end - self.start

    @property
    def last(self) -> int:
        return self.end - 1

    def contains(self, addr: int, length: int = 1) -> bool:
        return self.start <= addr and addr + length <= self.end


def regions() -> list[Region]:
    return [Region(n, s, e, note) for n, s, e, note in REGIONS]


def find_region(addr: int) -> Region | None:
    for r in regions():
        if r.contains(addr):
            return r
    return None


def overlaps(a: Region, b: Region) -> bool:
    return a.start < b.end and b.start < a.end


def overlaps_any(addr: int, length: int, exclude: str | None = None) -> list[Region]:
    hits = []
    for r in regions():
        if exclude and r.name == exclude:
            continue
        if r.start < addr + length and addr < r.end:
            hits.append(r)
    return hits


def is_executable_region(addr: int) -> bool:
    r = find_region(addr)
    return r is not None and r.name in {"APP1", "EXT_BOOT", "MAIN_BOOT"}


# ---------------------------------------------------------------------------
# 与源码宏的一致性期望：名字, 期望地址（None = 必须存在但不校验值）, 所属 region
# ---------------------------------------------------------------------------
EXPECTED_DEFINES: tuple[tuple[str, int | None], ...] = (
    ("APPLICATIONADDRESS1", 0x08006000),
    ("APPLICATIONADDRESS2", 0x08023000),
    ("APP_EXE_FLAG_ADDR", 0x08005400),
    ("LIFE_CNT_FLASH_ADDR", 0x08005640),
    ("DATAFLASH_BASE", 0x08800000),
    ("DATAFLASH_END", 0x0880FFFF),
)


@dataclass(frozen=True)
class DefineCheck:
    name: str
    expected: int | None
    actual: int | None
    rel: str
    ok: bool

    def as_dict(self) -> dict:
        return {
            "name": self.name,
            "expected": self.expected,
            "actual": self.actual,
            "file": self.rel,
            "ok": self.ok,
        }


def check_expected_defines(fw: Firmware) -> list[DefineCheck]:
    """核对两个工程里关键地址宏是否存在、是否等于分区表。"""
    out: list[DefineCheck] = []
    for name, expected in EXPECTED_DEFINES:
        hits = fw.defines_named(name)
        if not hits:
            out.append(DefineCheck(name, expected, None, "<缺失>", False))
            continue
        for d in hits:
            actual = fw.define_address(d.name)
            ok = actual is not None and (expected is None or actual == expected)
            out.append(DefineCheck(name, expected, actual, d.rel, ok))
    return out


def check_app_flag_page_layout(fw: Firmware) -> dict:
    """App 的 CHECK_A_OR_B 必须在标志页内，否则启动判断会读错区。"""
    d = fw.defmap.get("CHECK_A_OR_B")
    if d is None:
        return {"ok": False, "address": None, "region": None, "file": "<缺失>",
                "detail": "缺少 CHECK_A_OR_B 宏"}
    addr = fw.define_address("CHECK_A_OR_B")
    region = find_region(addr) if addr is not None else None
    ok = region is not None and region.name == "FLAG_PAGE" and addr == 0x08005400
    shown = f"{addr:#010x}" if addr is not None else "无法解析"
    return {
        "ok": ok,
        "address": addr,
        "region": region.name if region else None,
        "file": d.rel,
        "detail": f"CHECK_A_OR_B={shown} 位于 {region.name if region else '未映射区'}",
    }


def check_regions_cover_all_flash(fw: Firmware) -> list[str]:
    """主 Flash 从 0x08000000 到 FLASH_END 必须被分区表连续覆盖，不留空洞。"""
    problems: list[str] = []
    flash_end = fw.eval_define("FLASH_END")
    if flash_end is None:
        problems.append("缺少 FLASH_END 宏，无法校验覆盖")
        return problems
    main = [r for r in regions() if r.start < 0x08040000]
    cursor = 0x08000000
    for r in main:
        if r.start > cursor:
            problems.append(f"空洞：{cursor:#010x} ~ {r.start - 1:#010x} 未被任何区覆盖")
        elif r.start < cursor:
            problems.append(f"重叠：{r.name} 起点 {r.start:#010x} 早于上一区结束 {cursor:#010x}")
        cursor = max(cursor, r.end)
    if cursor - 1 != flash_end:
        problems.append(f"末尾不一致：分区表止于 {cursor - 1:#010x}，FLASH_END={flash_end:#010x}")
    return problems
