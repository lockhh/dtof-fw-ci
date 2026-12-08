"""P3 的起点：先用 0x0013 查询验证 CDB 链路，再扩命令族。"""

from __future__ import annotations

import allure
import pytest

from fwci import contract

pytestmark = [pytest.mark.hil]


@allure.feature("HIL CDB 链路")
@allure.story("状态查询 0x0013")
def test_query_returns_firmware_and_temperature(dut) -> None:
    reply = dut.query()
    assert reply["firmware"] == (0xA2, 0x0B)
    assert 10.0 <= reply["temperature_c"] <= 70.0


@allure.feature("HIL CDB 链路")
@allure.story("未知命令")
def test_unknown_command_returns_error_code(dut) -> None:
    reply = dut.cdb.request(0x00FF)
    assert bytes(reply["payload"]) == b"\x02", "未知命令应回 0x02"


@allure.feature("HIL CDB 链路")
@allure.story("坏帧")
def test_broken_frame_is_rejected(dut) -> None:
    """长度字段与 CRC 都不对的帧，DUT 必须拒绝而不是执行。"""
    broken = bytearray(contract.build_cdb_frame(0x0013))
    broken[-1] ^= 0xFF
    dut.regs.write(0x0020, bytes(broken))
    head = dut.regs.read(0x0022, 4)
    total = int.from_bytes(head[2:4], "big") + contract.CDB_FRAME_OVERHEAD
    reply = contract.parse_cdb_frame(dut.regs.read(0x0022, total))
    assert reply is not None
    assert bytes(reply["payload"]) == b"\x13", "坏帧应回长度/格式无效 0x13"
