"""可编程电源抽象：Fake 用于无硬件演练，SCPI 用于真台架。"""

from __future__ import annotations

import socket
from dataclasses import dataclass

from .errors import HilError


@dataclass
class PowerReading:
    voltage: float
    current_ma: float


class PowerSupply:
    """电源接口：上下电、设压设限、读回电压电流。"""

    def output_on(self) -> None:  # pragma: no cover - 接口
        raise NotImplementedError

    def output_off(self) -> None:  # pragma: no cover - 接口
        raise NotImplementedError

    def set_output(self, voltage: float, current_limit_a: float) -> None:  # pragma: no cover
        raise NotImplementedError

    def measure(self) -> PowerReading:  # pragma: no cover - 接口
        raise NotImplementedError


class OverCurrent(HilError):
    """电流超过限值：立即断电并报错，保护模组。"""


class FakePsu(PowerSupply):
    """仿真电源：上电后电流随打流状态变化，超限自动跳闸。"""

    def __init__(self, voltage: float = 12.0, current_limit_a: float = 0.2) -> None:
        self.voltage = voltage
        self.current_limit_a = current_limit_a
        self.on = False
        self.load_ma = 35.0        # 待机电流
        self.streaming_ma = 70.0   # 打流电流
        self.streaming = False
        self.trips = 0

    def output_on(self) -> None:
        self.on = True

    def output_off(self) -> None:
        self.on = False
        self.streaming = False

    def set_output(self, voltage: float, current_limit_a: float) -> None:
        self.voltage = voltage
        self.current_limit_a = current_limit_a

    def measure(self) -> PowerReading:
        current = 0.0 if not self.on else (self.streaming_ma if self.streaming else self.load_ma)
        if current > self.current_limit_a * 1000:
            self.on = False
            self.trips += 1
            raise OverCurrent(f"电流 {current:.0f} mA 超过限值 {self.current_limit_a * 1000:.0f} mA，已断电保护")
        return PowerReading(self.voltage if self.on else 0.0, current)


class ScpiPsu(PowerSupply):
    """最小 SCPI 电源驱动（LAN 口，默认 5025）。字段名按常见设备写，接新设备时改 _cmd 即可。"""

    def __init__(self, host: str, port: int = 5025, timeout: float = 2.0) -> None:
        self._sock = socket.create_connection((host, port), timeout=timeout)
        self._sock.settimeout(timeout)

    def _cmd(self, text: str) -> str:
        self._sock.sendall((text + "\n").encode("ascii"))
        return self._sock.recv(256).decode("ascii", "replace").strip()

    def output_on(self) -> None:
        self._cmd("OUTP ON")

    def output_off(self) -> None:
        self._cmd("OUTP OFF")

    def set_output(self, voltage: float, current_limit_a: float) -> None:
        self._cmd(f"VOLT {voltage:.2f}")
        self._cmd(f"CURR {current_limit_a:.3f}")

    def measure(self) -> PowerReading:
        return PowerReading(float(self._cmd("MEAS:VOLT?")), float(self._cmd("MEAS:CURR?")) * 1000)

    def close(self) -> None:
        self._sock.close()
