"""P0 台架自检：先证明台架本身是好的，再谈被测固件。"""

from __future__ import annotations

import allure
import pytest

from fwci.hil.errors import BenchNotReady
from fwci.hil.psu import OverCurrent

pytestmark = [pytest.mark.hil, pytest.mark.gate]


@allure.feature("HIL 台架自检")
@allure.story("上电与就绪")
def test_power_on_reaches_ready(bench) -> None:
    bench.reset()
    assert bench.dut.identity()["product"] == "TM-FS1H"


@allure.feature("HIL 台架自检")
@allure.story("上电与就绪")
def test_power_off_is_really_off(bench) -> None:
    bench.power_off()
    assert bench.bus.probe(0x3C) is False
    bench.power_on()
    bench.wait_ready()


@allure.feature("HIL 台架自检")
@allure.story("就绪判定")
def test_wait_ready_times_out_when_device_silent(bench) -> None:
    bench.power_off()
    with pytest.raises(BenchNotReady):
        bench.wait_ready(timeout_s=0.1)


@allure.feature("HIL 台架自检")
@allure.story("电流保护")
def test_over_current_trips_psu(bench) -> None:
    """限流值故意调小：打流后必须跳闸断电，而不是把模组烧了。"""
    bench.psu.set_output(12.0, 0.04)
    bench.psu.output_on()
    bench.psu.streaming = True
    with pytest.raises(OverCurrent):
        bench.psu.measure()
    assert bench.psu.on is False


@allure.feature("HIL 台架自检")
@allure.story("现场快照")
def test_snapshot_has_psu_and_identity(bench) -> None:
    snapshot = bench.snapshot()
    assert snapshot["bench"]["driver"] == "fake"
    assert snapshot["identity"]["product"] == "TM-FS1H"
    assert "voltage" in snapshot["psu"]
