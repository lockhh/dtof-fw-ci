"""寄存器访问、CDB 主机、DUT 三层薄封装。

分层理由：
- Regs 只管「带重试和总线恢复的读写」；
- CdbHost 只管「把 CDB 帧塞进邮件箱、等应答」；
- Dut 只管「用产品语言表达动作」，测试里不出现裸地址。
"""

from __future__ import annotations

import time

from .. import contract
from .errors import BusError, DeviceTimeout

REG_CDB_WRITE = 0x0020
REG_CDB_READ = 0x0022
REG_STREAM = 0x0800
REG_FRAME_RATE = 0x0820
REG_STATUS = 0x1000
REG_TEMP = 0x1116


class Regs:
    """16 位寄存器地址的读写；NACK 重试 + 用尽后恢复总线再试一次。"""

    def __init__(self, bus, addr7: int = 0x3C, retries: int = 3) -> None:
        self.bus = bus
        self.addr7 = addr7
        self.retries = retries

    def _call(self, fn, *args):
        last: Exception | None = None
        for _ in range(self.retries):
            try:
                return fn(*args)
            except BusError as exc:
                last = exc
        self.bus.recover()
        try:
            return fn(*args)
        except BusError as exc:
            raise BusError(f"重试 {self.retries} 次并恢复总线后仍失败：{exc}") from exc

    def read(self, addr: int, length: int) -> bytes:
        return self._call(self.bus.read, self.addr7, addr, length)

    def write(self, addr: int, data: bytes) -> None:
        self._call(self.bus.write, self.addr7, addr, data)

    def read_u8(self, addr: int) -> int:
        return self.read(addr, 1)[0]

    def write_u8(self, addr: int, value: int) -> None:
        self.write(addr, bytes([value & 0xFF]))


class CdbHost:
    """CDB 请求：写 0x0020，轮询 0x0022 直到拿到完整应答帧。"""

    def __init__(self, regs: Regs, timeout_s: float = 2.0, poll_s: float = 0.01) -> None:
        self.regs = regs
        self.timeout_s = timeout_s
        self.poll_s = poll_s
        self.counter = 0

    def request(self, cmd: int, payload: bytes = b"") -> dict[str, object]:
        self.counter = (self.counter + 1) & 0xFFFF
        frame = contract.build_cdb_frame(cmd, payload, self.counter)
        self.regs.write(REG_CDB_WRITE, frame)
        deadline = time.monotonic() + self.timeout_s
        while time.monotonic() < deadline:
            head = self.regs.read(REG_CDB_READ, 4)
            length = int.from_bytes(head[2:4], "big")
            total = length + contract.CDB_FRAME_OVERHEAD
            if total <= 4 or total > 512:
                time.sleep(self.poll_s)
                continue
            parsed = contract.parse_cdb_frame(self.regs.read(REG_CDB_READ, total))
            if parsed and int(parsed["counter"]) == self.counter:
                return parsed
            time.sleep(self.poll_s)
        raise DeviceTimeout(f"命令 0x{cmd:04X} 在 {self.timeout_s}s 内没有有效应答")


class Dut:
    """被测模组：身份、状态、控制面动作。"""

    def __init__(self, regs: Regs) -> None:
        self.regs = regs
        self.cdb = CdbHost(regs)

    def identity(self) -> dict[str, object]:
        return {
            "protocol": tuple(self.regs.read(0x0000, 2)),
            "vendor": self.regs.read(0x0010, 6).rstrip(b"\x00").decode("ascii", "replace"),
            "product": self.regs.read(0x0020, 7).rstrip(b"\x00").decode("ascii", "replace"),
            "hardware": tuple(self.regs.read(0x0040, 2)),
            "bootloader": tuple(self.regs.read(0x0050, 2)),
            "firmware": tuple(self.regs.read(0x0052, 2)),
            "serial": self.regs.read(0x0060, 20).rstrip(b"\x00").decode("ascii", "replace"),
        }

    def temperature_c(self) -> float:
        raw = self.regs.read_u8(REG_TEMP) | (self.regs.read_u8(REG_TEMP + 1) << 8)
        return raw / 100.0

    def status(self) -> dict[str, object]:
        bits = self.regs.read_u8(REG_STATUS)
        return {"raw": bits, "streaming": bool(bits & 0x01), "fault": bool(bits & 0x80)}

    def set_frame_rate(self, hz: int) -> None:
        self.regs.write_u8(REG_FRAME_RATE, hz)

    def frame_rate(self) -> int:
        return self.regs.read_u8(REG_FRAME_RATE)

    def start_stream(self) -> None:
        self.regs.write_u8(REG_STREAM, 0x01)

    def stop_stream(self) -> None:
        self.regs.write_u8(REG_STREAM, 0x00)

    def query(self) -> dict[str, object]:
        """0x0013 状态查询：固件版本 + 运行时长 + 温度。"""
        reply = self.cdb.request(0x0013)
        payload = bytes(reply["payload"])
        return {
            "firmware": tuple(payload[0:2]) if len(payload) >= 2 else (),
            "uptime_s": int.from_bytes(payload[2:6], "big") if len(payload) >= 6 else 0,
            "temperature_c": int.from_bytes(payload[6:8], "little") / 100.0 if len(payload) >= 8 else 0.0,
        }
