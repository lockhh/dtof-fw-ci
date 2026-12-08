"""台架：装配电源、总线、DUT、串口旁路，并提供上下电与就绪判定。

`python -m fwci.hil.bench --bench config/bench.fake.yaml --selftest` 可以在没有硬件时先验证这套代码。
"""

from __future__ import annotations

import json
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

import yaml

from .errors import BenchConfigError, BenchNotReady
from .fake_device import FakeDevice
from .i2c import FakeI2C
from .psu import FakePsu, PowerSupply
from .regs import Dut, Regs

ROOT = Path(__file__).resolve().parents[2]


@dataclass
class BenchConfig:
    name: str = "fake"
    driver: str = "fake"
    psu_voltage: float = 12.0
    psu_current_limit_a: float = 0.2
    i2c_addr7: int = 0x3C
    boot_wait_s: float = 0.2
    reset_settle_s: float = 0.05
    tap: dict = field(default_factory=dict)

    def as_dict(self) -> dict:
        return {
            "name": self.name,
            "driver": self.driver,
            "psu_voltage": self.psu_voltage,
            "psu_current_limit_a": self.psu_current_limit_a,
            "i2c_addr7": f"0x{self.i2c_addr7:02X}",
        }


def load_bench_config(path: str | Path) -> BenchConfig:
    path = Path(path)
    if not path.is_file():
        raise BenchConfigError(f"台架配置不存在：{path}")
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    bench = data.get("bench") or {}
    if not isinstance(bench, dict):
        raise BenchConfigError("bench 段必须是映射")
    known = {f for f in BenchConfig.__dataclass_fields__}
    unknown = set(bench) - known
    if unknown:
        raise BenchConfigError(f"bench 段有未知字段：{sorted(unknown)}")
    return BenchConfig(**bench)


class Bench:
    """一台台架。`fake` 驱动用于演练，`real` 留给真机接线的驱动。"""

    def __init__(self, config: BenchConfig) -> None:
        self.config = config
        self.psu: PowerSupply
        self.device: FakeDevice | None = None
        self.tap_frames: list[bytes] = []
        if config.driver == "fake":
            self.device = FakeDevice()
            self.psu = FakePsu(config.psu_voltage, config.psu_current_limit_a)
            self.bus = FakeI2C(self.device)
        else:
            raise BenchConfigError(
                f"驱动 {config.driver!r} 还没实现：真机请补 fwci/hil/ 下的 CH347 与 SCPI 驱动后再用"
            )
        self.regs = Regs(self.bus, config.i2c_addr7)
        self.dut = Dut(self.regs)

    # ---- 电源与复位 ----
    def power_off(self) -> None:
        self.psu.output_off()
        if self.device is not None:
            self.device.powered = False

    def power_on(self) -> None:
        self.psu.set_output(self.config.psu_voltage, self.config.psu_current_limit_a)
        self.psu.output_on()
        if self.device is not None:
            self.device.power_cycle()
        time.sleep(self.config.boot_wait_s)

    def reset(self) -> None:
        """冷复位：断电 → 上电 → 等就绪。每条用例开头都该调它。"""
        self.power_off()
        self.bus.recover()
        clear = getattr(self.bus, "clear_faults", None)
        if callable(clear):
            clear()
        time.sleep(self.config.reset_settle_s)
        self.power_on()
        self.wait_ready()

    # ---- 就绪判定：三步全过才算好，不许用固定 sleep ----
    def wait_ready(self, timeout_s: float = 5.0) -> None:
        deadline = time.monotonic() + timeout_s
        last = "未开始"
        while time.monotonic() < deadline:
            try:
                if not self.bus.probe(self.config.i2c_addr7):
                    last = "I2C 无应答"
                else:
                    identity = self.dut.identity()
                    if identity["bootloader"] == (0xFF, 0xFF):
                        last = "版本读回 0xFFFF"
                    elif self.dut.status()["fault"]:
                        last = "状态位报告故障"
                    else:
                        return
            except Exception as exc:  # noqa: BLE001 - 就绪判定要吞掉瞬时错误继续轮询
                last = f"{type(exc).__name__}: {exc}"
            time.sleep(0.01)
        raise BenchNotReady(f"{timeout_s}s 内没有就绪，最后状态：{last}")

    def snapshot(self) -> dict:
        """失败时贴进 Allure 的现场快照。"""
        try:
            reading = self.psu.measure()
            psu = {"voltage": reading.voltage, "current_ma": reading.current_ma}
        except Exception as exc:  # noqa: BLE001
            psu = {"error": str(exc)}
        try:
            identity = self.dut.identity()
            status = self.dut.status()
        except Exception as exc:  # noqa: BLE001
            identity, status = {"error": str(exc)}, {}
        tap = self.device.tap_frames if self.device is not None else self.tap_frames
        return {
            "bench": self.config.as_dict(),
            "psu": psu,
            "identity": identity,
            "status": status,
            "tap_frames": [frame.hex() for frame in tap],
        }

    def close(self) -> None:
        try:
            self.power_off()
        finally:
            closer = getattr(self.psu, "close", None)
            if callable(closer):
                closer()


def main(argv: list[str] | None = None) -> int:
    import argparse

    parser = argparse.ArgumentParser(description="HIL 台架自检")
    parser.add_argument("--bench", default=str(ROOT / "config" / "bench.fake.yaml"))
    parser.add_argument("--selftest", action="store_true", help="上电、读身份、打印快照")
    parser.add_argument("--power-off", action="store_true", help="直接断电并退出")
    args = parser.parse_args(argv)

    bench = Bench(load_bench_config(args.bench))
    try:
        if args.power_off:
            bench.power_off()
            print(json.dumps({"power": "off"}, ensure_ascii=False))
            return 0
        bench.reset()
        if args.selftest:
            print(json.dumps(bench.snapshot(), ensure_ascii=False, indent=2))
        return 0
    finally:
        bench.close()


if __name__ == "__main__":
    sys.exit(main())
