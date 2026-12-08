"""P2 控制面写入：改寄存器、读回、验证串口旁路真的发出了命令。"""

from __future__ import annotations

import allure
import pytest

from fwci.hil.errors import BusError

pytestmark = [pytest.mark.hil]


@allure.feature("HIL 控制面")
@allure.story("帧率")
def test_frame_rate_write_readback(dut) -> None:
    dut.set_frame_rate(5)
    assert dut.frame_rate() == 5
    dut.set_frame_rate(10)
    assert dut.frame_rate() == 10


@allure.feature("HIL 控制面")
@allure.story("打流")
def test_start_stream_updates_status_and_emits_frame(dut, bench) -> None:
    dut.start_stream()
    assert dut.status()["streaming"] is True
    opcodes = [int(frame[1:3].hex(), 16) for frame in bench.device.tap_frames]
    assert 0x0134 in opcodes, "串口旁路没看到打流命令"


@allure.feature("HIL 控制面")
@allure.story("打流")
def test_stop_stream_clears_status(dut) -> None:
    dut.start_stream()
    dut.stop_stream()
    assert dut.status()["streaming"] is False


@allure.feature("HIL 控制面")
@allure.story("总线容错")
def test_single_nack_is_retried(dut, bench) -> None:
    bench.bus.nack_next = 2
    assert dut.frame_rate() == 10
    assert bench.bus.nacks_total == 2


@allure.feature("HIL 控制面")
@allure.story("总线容错")
def test_persistent_nack_raises_bus_error(dut, bench) -> None:
    bench.bus.nack_next = -1
    with pytest.raises(BusError):
        dut.identity()
    assert bench.bus.recoveries >= 1
