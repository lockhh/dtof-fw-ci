"""L3 契约测试：Boot 与 App 必须对同一批地址、命令码、日志分区说同一套话。

这类问题在单工程里看不出来，只有把两个工程摆在一起比对才会暴露。
"""

from __future__ import annotations

import allure
import pytest

from fwci import contract
from fwci import crc32 as crc
from fwci.firmware import Firmware

pytestmark = [pytest.mark.contract, allure.feature("契约测试"), allure.story("Boot ↔ App 一致性")]


@allure.title("共用宏取值一致：{name}")
@allure.severity(allure.severity_level.CRITICAL)
@pytest.mark.parametrize("name", contract.SHARED_SYMBOLS)
def test_shared_symbol_matches(name: str, firmware: Firmware) -> None:
    drift = contract.shared_symbol_drift(firmware, (name,))
    assert not drift, "\n".join(drift)


@allure.title("bootloader 与寿命计数源码逐字节相同")
@allure.severity(allure.severity_level.NORMAL)
def test_identical_files_do_not_drift(firmware: Firmware) -> None:
    drift = contract.identical_file_drift(firmware)
    assert not drift, "\n".join(drift)


@allure.title("CDB 错误码表两工程一致")
@allure.severity(allure.severity_level.CRITICAL)
def test_cdb_error_codes_agree(firmware: Firmware) -> None:
    drift = contract.error_code_drift(firmware)
    assert not drift, "\n".join(drift)


@allure.title("CDB 帧编解码往返一致（含 CRC32）")
@allure.severity(allure.severity_level.CRITICAL)
@pytest.mark.parametrize(
    "cmd, payload, counter",
    [
        (0x0010, b"", 0),
        (0x0011, b"\x01", 1),
        (0x0021, bytes(range(16)), 0xFFFF),
        (0x0023, b"\xff" * 64, 7),
    ],
)
def test_cdb_frame_round_trip(cmd: int, payload: bytes, counter: int) -> None:
    frame = contract.build_cdb_frame(cmd, payload, counter)
    assert len(frame) == len(payload) + contract.CDB_FRAME_OVERHEAD

    parsed = contract.parse_cdb_frame(frame)
    assert parsed is not None
    assert parsed["cmd"] == cmd
    assert parsed["payload"] == payload
    assert parsed["counter"] == counter


@allure.title("CDB 帧校验：坏长度、坏 CRC 必须拒绝")
@allure.severity(allure.severity_level.CRITICAL)
def test_cdb_frame_rejects_corruption() -> None:
    good = contract.build_cdb_frame(0x0021, b"\x01\x02\x03\x04")

    truncated = good[:-1]
    assert contract.parse_cdb_frame(truncated) is None

    wrong_crc = good[:-4] + b"\x00\x00\x00\x00"
    assert contract.parse_cdb_frame(wrong_crc) is None

    padded = good + b"\x00"
    assert contract.parse_cdb_frame(padded) is None


@allure.title("CRC32 与固件实测向量一致")
@allure.severity(allure.severity_level.CRITICAL)
def test_crc32_reference_vectors() -> None:
    """锚点来自在板上（gcc 4.7 + 真实表）跑出来的值，见 host/cases/test_crc32.c。"""
    assert crc.dtof_crc32(b"") == 0x00000000
    assert crc.dtof_crc32(b"123456789") == 0x1697D06A
    assert crc.dtof_crc32(b"abc") == 0xEBE963C8
    assert crc.dtof_crc32(b"a") == 0xAA7B2B08


@allure.title("固件 CRC32 不是标准 CRC-32（已知差异，防误改）")
@allure.severity(allure.severity_level.NORMAL)
def test_crc32_differs_from_standard() -> None:
    """固件用反射多项式 0xC8DF352F；标准 CRC-32 是 0xEDB88320。

    这条用例是"护栏"：哪天有人把 fwci/crc32.py 改成标准算法，
    它会立刻失败，避免契约帧的 CRC 和固件悄悄错开。
    """
    standard = 0xCBF43926
    assert crc.dtof_crc32(b"123456789") != standard
    assert crc.POLY_REFLECTED == 0xC8DF352F


@allure.title("Flash 分区地图与固件宏一致")
@allure.severity(allure.severity_level.BLOCKER)
def test_flash_map_matches_firmware(firmware: Firmware) -> None:
    checks = contract_flash_checks(firmware)
    allure.attach("\n".join(checks) or "（全部一致）", name="分区核对",
                  attachment_type=allure.attachment_type.TEXT)
    assert not checks, "\n".join(checks)


def contract_flash_checks(firmware: Firmware) -> list[str]:
    """把 flashmap 的三项检查统一成「人类可读的问题列表」。"""
    from fwci import flashmap

    issues: list[str] = []
    for check in flashmap.check_expected_defines(firmware):
        if not check.ok:
            shown = f"{check.actual:#x}" if check.actual is not None else "无法解析"
            expected = f"{check.expected:#x}" if check.expected is not None else "任意"
            issues.append(f"{check.name}（{check.rel}）期望 {expected}，实际 {shown}")
    flag = flashmap.check_app_flag_page_layout(firmware)
    if not flag["ok"]:
        issues.append(f"标志页布局错误：{flag['detail']}")
    issues += flashmap.check_regions_cover_all_flash(firmware)
    return issues


@allure.title("EEPROM 日志分区布局合法")
@allure.severity(allure.severity_level.CRITICAL)
def test_eeprom_log_layout(settings, firmware: Firmware) -> None:
    regions = contract.eeprom_regions(firmware)
    issues = contract.eeprom_issues(regions)

    known, unknown = [], []
    for issue in issues:
        if settings.contract_issue_for("eeprom-region-capacity", issue):
            known.append(issue)
        else:
            unknown.append(issue)

    allure.attach(
        "\n".join(
            f"{r.name:6} 区头 {r.format_version_addr:#06x} 数据 {r.data_start:#06x}~{r.data_end:#06x} "
            f"单条 {r.single_log_len:3} 字节 共 {r.capacity_entries:4} 条"
            for r in regions
        ) or "（未解析到日志区）",
        name="EEPROM 分区",
        attachment_type=allure.attachment_type.TEXT,
    )
    if known:
        allure.attach("\n".join(known), name="已登记契约问题",
                      attachment_type=allure.attachment_type.TEXT)

    assert len(unknown) <= settings.max_violations, (
        f"发现 {len(unknown)} 个未登记的契约问题：\n" + "\n".join(unknown)
    )


@allure.title("已登记契约问题仍然存在：{issue_id}")
@allure.severity(allure.severity_level.NORMAL)
def test_known_contract_issue_is_still_live(issue_id, settings, firmware: Firmware) -> None:
    issue = next((i for i in settings.known_contract_issues if i["id"] == issue_id), None)
    assert issue is not None
    regions = contract.eeprom_regions(firmware)
    issues = contract.eeprom_issues(regions)
    matched = [i for i in issues if settings.contract_issue_for(issue.get("check", ""), i)]

    allure.attach("\n".join(matched) or "（未命中）", name=f"{issue_id} 命中明细",
                  attachment_type=allure.attachment_type.TEXT)
    assert matched, (
        f"{issue_id}（{issue.get('title')}）已经不复现。"
        "若确认已修复，请从 config/gate.yaml 的 contract.known_issues 删除该条。"
    )
