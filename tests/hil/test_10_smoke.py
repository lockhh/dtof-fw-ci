"""P1 只读冒烟：只读寄存器，不改变任何状态，可以随便跑。"""

from __future__ import annotations

import allure
import pytest

pytestmark = [pytest.mark.hil]


@allure.feature("HIL 只读冒烟")
@allure.story("身份信息")
def test_identity_strings(dut) -> None:
    identity = dut.identity()
    assert identity["vendor"] == "HUAWEI"
    assert identity["product"] == "TM-FS1H"
    assert identity["serial"].startswith("TM")


@allure.feature("HIL 只读冒烟")
@allure.story("身份信息")
def test_protocol_and_versions(dut) -> None:
    identity = dut.identity()
    assert identity["protocol"] == (0x00, 0x04)
    assert identity["hardware"] == (0x10, 0x00), "硬件版本不是八通道"
    assert identity["bootloader"] == (0x01, 0x3C)


@allure.feature("HIL 只读冒烟")
@allure.story("温度")
def test_temperature_in_plausible_range(dut) -> None:
    """0.01℃ 单位；常温台架上应在 10~70℃。"""
    temperature = dut.temperature_c()
    assert 10.0 <= temperature <= 70.0, f"温度 {temperature}℃ 不合理"


@allure.feature("HIL 只读冒烟")
@allure.story("状态")
def test_status_is_clean_after_reset(dut) -> None:
    status = dut.status()
    assert status["streaming"] is False
    assert status["fault"] is False
