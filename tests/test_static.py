"""L1 静态检查：先把代码"照一遍 X 光"，不过关就不必谈测试。

判定标准全部来自 config/gate.yaml：
- max_errors / max_warnings 控制新问题的容忍度；
- defects 里登记的是已知缺陷，既不算新问题，又必须被证明仍然存在（防止基线失效后悄悄放过）。
"""

from __future__ import annotations

import json

import allure
import pytest

from fwci import rules
from fwci.firmware import Firmware

pytestmark = [pytest.mark.static, allure.feature("静态检查"), allure.story("代码规则")]


def _format_findings(items: list) -> str:
    if not items:
        return "（无）"
    return "\n".join(
        f"{f.severity.upper():7} {f.rule:24} {f.where():40} {f.message}" for f in items
    )


@allure.title("固件规模与解析健康度")
@allure.severity(allure.severity_level.CRITICAL)
def test_firmware_inventory(firmware: Firmware) -> None:
    """解析器必须真的读到了东西，否则后面的"零问题"没有意义。"""
    assert len(firmware.files) >= 10, f"只扫到 {len(firmware.files)} 个文件，路径可能配错了"
    assert firmware.functions, "一个函数都没解析出来，解析器或源码格式有问题"
    assert firmware.defines, "一个宏都没解析出来"

    names = [f.rel for f in firmware.files]
    assert len(names) == len(set(names)), "出现了重复的相对路径"

    for name in ("boot", "app"):
        assert any(n.startswith(f"{name}/") for n in names), f"缺少 {name} 工程的源文件"
        assert any(n.startswith(f"{name}/main.c") for n in names), f"{name} 工程少了 main.c"


@allure.title("解析结果自洽：函数名与结构体字段没有明显错乱")
@allure.severity(allure.severity_level.NORMAL)
def test_parser_sanity(firmware: Firmware) -> None:
    bad = [f"{fn.rel}:{fn.start_line} {fn.name}" for fn in firmware.functions
           if fn.name in {"if", "for", "while", "switch", "return", "sizeof"}]
    assert not bad, f"把关键字当成了函数名：{bad}"

    empty_structs = [s.name for s in firmware.structs if not s.fields]
    assert not empty_structs, f"这些结构体一个字段都没解析到：{empty_structs}"


@allure.title("静态检查零阻断问题")
@allure.severity(allure.severity_level.BLOCKER)
def test_no_blocking_static_issues(settings, findings) -> None:
    """除已登记缺陷外，不允许出现 error 级问题。"""
    expected, unexpected = rules.split_expected(findings, settings)
    blocking = [f for f in unexpected if f.severity == "error"]

    allure.attach(_format_findings(blocking), name="阻断问题", attachment_type=allure.attachment_type.TEXT)
    summary = {
        "问题总数": len(findings),
        "分级统计": rules.summarize(findings),
        "已登记缺陷命中": {k: len(v) for k, v in expected.items()},
        "未登记问题": len(unexpected),
    }
    allure.attach(json.dumps(summary, ensure_ascii=False, indent=2),
                  name="静态检查汇总", attachment_type=allure.attachment_type.JSON)

    assert not blocking, (
        f"发现 {len(blocking)} 个未登记的 error 级问题（阈值 {settings.max_errors}）：\n"
        + _format_findings(blocking)
    )


@allure.title("静态检查警告不超预算")
@allure.severity(allure.severity_level.NORMAL)
def test_warning_budget(settings, findings) -> None:
    _expected, unexpected = rules.split_expected(findings, settings)
    warnings = [f for f in unexpected if f.severity == "warning"]
    allure.attach(_format_findings(warnings), name="未登记警告", attachment_type=allure.attachment_type.TEXT)
    assert len(warnings) <= settings.max_warnings, (
        f"未登记警告 {len(warnings)} 条，超过预算 {settings.max_warnings} 条：\n"
        + _format_findings(warnings)
    )


@allure.title("已知缺陷基线仍然有效：{defect_id}")
@allure.severity(allure.severity_level.CRITICAL)
def test_baseline_entry_is_still_live(defect_id, settings, findings) -> None:
    """基线里登记的缺陷必须还能被规则抓到。

    如果这里红了，说明缺陷已经被修好——是好事，去 config/gate.yaml 删掉对应条目即可。
    留着过期基线等于给未来的同类问题永久开绿灯。
    """
    expected, _ = rules.split_expected(findings, settings)
    defect = settings.defect_by_id(defect_id)
    assert defect is not None
    matched = expected.get(defect_id) or []
    allure.attach(_format_findings(matched), name=f"{defect_id} 命中明细",
                  attachment_type=allure.attachment_type.TEXT)
    assert matched, (
        f"{defect_id}（{defect.get('title')}）在固件里已经找不到了。\n"
        "如果确认已修复，请从 config/gate.yaml 的 defects 列表删除该条基线。"
    )


# ---------------------------------------------------------------------------
# 「期望行为」用例：描述代码本该怎么写，如今因为真实缺陷而失败，所以标 xfail。
# 缺陷修好后它们会自动 XPASS，strict 模式会把它变成失败，提醒清理基线。
# ---------------------------------------------------------------------------

@allure.title("I2C 错误中断里不能关掉自己的中断使能")
@allure.severity(allure.severity_level.BLOCKER)
@pytest.mark.xfail(strict=True, reason="BUG-APP-I2C-ER-01：App 的 I2C1_ER_IRQHandler 末尾关闭了 ADDM/RBNE/STPDET 中断")
def test_interrupt_handler_must_not_disable_own_interrupts(settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get("BUG-APP-I2C-ER-01"), (
        "错误中断处理函数把从机中断关了，一次总线错误后 MCU 将永久不应答：\n"
        + _format_findings(expected.get("BUG-APP-I2C-ER-01") or [])
    )


@allure.title("PMIC 告警字段是 1 位布尔，不能直接塞寄存器掩码")
@allure.severity(allure.severity_level.BLOCKER)
@pytest.mark.xfail(strict=True, reason="BUG-APP-PMIC-BITFIELD-01：pmic_alarm_register 的 1 位位域被赋 0x02/0x04/0x4000")
def test_pmic_alarm_fields_are_boolean(settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get("BUG-APP-PMIC-BITFIELD-01"), (
        "位域只有 1 位，赋 0x02/0x04/0x4000 后全部截断成 1 位，只有 BUCK1 能报：\n"
        + _format_findings(expected.get("BUG-APP-PMIC-BITFIELD-01") or [])
    )


@allure.title("局部变量不能遮蔽同工程的全局变量")
@allure.severity(allure.severity_level.NORMAL)
@pytest.mark.xfail(strict=True, reason="BUG-APP-SHADOW-OTP-01：control.c 局部数组 otp_head 遮蔽全局结构体")
def test_local_must_not_shadow_global(settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get("BUG-APP-SHADOW-OTP-01"), (
        "局部 otp_head 遮蔽了全局 otp_head，函数内读写的不是同一块内存：\n"
        + _format_findings(expected.get("BUG-APP-SHADOW-OTP-01") or [])
    )


@allure.title("看门狗必须真的被启动")
@allure.severity(allure.severity_level.BLOCKER)
@pytest.mark.xfail(strict=True, reason="BUG-APP-WDT-01 / BUG-BOOT-WDT-01：喂狗调用存在但 fwdgt_init 从未被调用")
@pytest.mark.parametrize("defect", ["BUG-APP-WDT-01", "BUG-BOOT-WDT-01"])
def test_watchdog_must_be_armed(defect, settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get(defect), (
        "满地都是 fwdgt_counter_reload()，但看门狗从没被初始化，等于没开：\n"
        + _format_findings(expected.get(defect) or [])
    )


@allure.title("Boot 升级完成后必须自己置位 ota_ok")
@allure.severity(allure.severity_level.CRITICAL)
@pytest.mark.xfail(strict=True, reason="BUG-BOOT-OTA-FLAG-01：st.ota_ok=OTA_OK 被注释，Boot 到点不会跳转")
def test_boot_must_set_ota_ok(settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get("BUG-BOOT-OTA-FLAG-01"), (
        "升级收尾没有置 ota_ok，跳转依赖上电初值，一次复位后就再也不会跳：\n"
        + _format_findings(expected.get("BUG-BOOT-OTA-FLAG-01") or [])
    )


@allure.title("长度不足时必须提前返回，不能用负数当下标")
@allure.severity(allure.severity_level.BLOCKER)
@pytest.mark.xfail(strict=True, reason="BUG-APP-CRC-GUARD-01：chk_length<4 的分支只置错误码没有 return")
def test_length_must_be_checked_before_indexing(settings, findings) -> None:
    expected, _ = rules.split_expected(findings, settings)
    assert not expected.get("BUG-APP-CRC-GUARD-01"), (
        "长度不足 4 时不返回，随后用 len-4 当下标，越界读：\n"
        + _format_findings(expected.get("BUG-APP-CRC-GUARD-01") or [])
    )
