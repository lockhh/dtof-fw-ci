"""I2C 主机抽象：Fake 用内存寄存器模型，CH347 留给真台架。

务必注意地址口径：固件里的 0x78 是 8 位写法，主机侧一律用 7 位 0x3C。
"""

from __future__ import annotations

from .errors import BusError


class I2CMaster:
    """主机接口：probe 探活、按 16 位寄存器地址读写一帧、总线恢复。"""

    def probe(self, addr7: int) -> bool:  # pragma: no cover - 接口
        raise NotImplementedError

    def read(self, addr7: int, start: int, length: int) -> bytes:  # pragma: no cover
        raise NotImplementedError

    def write(self, addr7: int, start: int, data: bytes) -> None:  # pragma: no cover
        raise NotImplementedError

    def recover(self) -> None:  # pragma: no cover - 接口
        raise NotImplementedError


class FakeI2C(I2CMaster):
    """仿真总线：直接读写 FakeDevice 的寄存器表，可注入 NACK 验证重试。"""

    def __init__(self, device) -> None:
        self.device = device
        self.nack_next = 0      # 接下来多少次访问返回 NACK
        self.nacks_total = 0
        self.recoveries = 0

    def probe(self, addr7: int) -> bool:
        if not self.device.powered:
            return False
        if self.nack_next != 0:
            if self.nack_next > 0:
                self.nack_next -= 1
            self.nacks_total += 1
            return False
        return True

    def _access(self) -> None:
        # nack_next < 0 表示持续故障（总线断线），重试与恢复都救不回来
        if self.nack_next != 0:
            if self.nack_next > 0:
                self.nack_next -= 1
            self.nacks_total += 1
            raise BusError("NACK")

    def read(self, addr7: int, start: int, length: int) -> bytes:
        self._access()
        return self.device.read(start, length)

    def write(self, addr7: int, start: int, data: bytes) -> None:
        self._access()
        self.device.write(start, data)

    def recover(self) -> None:
        """真台架上这里要发 9 个 SCL + STOP；仿真只需要清掉瞬时故障。"""
        self.recoveries += 1
        if self.nack_next > 0:
            self.nack_next = 0

    def clear_faults(self) -> None:
        """台架重置时清掉所有注入故障（含 -1 持续故障），保证用例之间互不污染。"""
        self.nack_next = 0
