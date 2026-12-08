"""仿真 DUT：一份寄存器表 + CDB 邮件箱 + 串口旁路记录。

数值来自 App 侧的寄存器默认值（control.c 的 base_message_register_map）。
接真机时这个类不参与，只用于无硬件时演练测试代码本身。
"""

from __future__ import annotations

from .. import contract

PROTOCOL = (0x00, 0x04)
VENDOR = b"HUAWEI"
PRODUCT = b"TM-FS1H"
HW_VERSION = (0x10, 0x00)
BOOTLOADER = (0x01, 0x3C)
FIRMWARE = (0xA2, 0x0B)
SERIAL = b"TM0000000000000001"

REG_STREAM = 0x0800
REG_FRAME_RATE = 0x0820
REG_STATUS = 0x1000
REG_TEMP = 0x1116
REG_CDB_WRITE = 0x0020
REG_CDB_READ = 0x0022


class FakeDevice:
    """寄存器按字节存放；写入控制寄存器时同步更新状态并记录串口旁路帧。"""

    def __init__(self) -> None:
        self.powered = False
        self.uptime_s = 0
        self.stream_on = False
        self.frame_rate = 10
        self.tap_frames: list[bytes] = []
        self.cdb_reply = b""
        self.mem: dict[int, int] = {}
        self._boot_identity()
        self.power_cycle()

    def _boot_identity(self) -> None:
        mem = self.mem
        for i, value in enumerate(PROTOCOL):
            mem[0x0000 + i] = value
        for i, value in enumerate(VENDOR):
            mem[0x0010 + i] = value
        for i, value in enumerate(PRODUCT):
            mem[0x0020 + i] = value
        for i, value in enumerate(HW_VERSION):
            mem[0x0040 + i] = value
        for i, value in enumerate(BOOTLOADER):
            mem[0x0050 + i] = value
        for i, value in enumerate(FIRMWARE):
            mem[0x0052 + i] = value
        for i, value in enumerate(SERIAL):
            mem[0x0060 + i] = value

    def power_cycle(self) -> None:
        self.powered = True
        self.stream_on = False
        self.tap_frames.clear()
        self.cdb_reply = b""
        self.mem[REG_FRAME_RATE] = 10
        self.mem[REG_STATUS] = 0x00
        self._set_temp(3300)

    def _set_temp(self, centi_c: int) -> None:
        self.mem[REG_TEMP] = centi_c & 0xFF
        self.mem[REG_TEMP + 1] = (centi_c >> 8) & 0xFF

    def read(self, start: int, length: int) -> bytes:
        return bytes(self.mem.get(start + i, 0xFF) for i in range(length))

    def read_u16(self, start: int) -> int:
        raw = self.read(start, 2)
        return raw[0] | (raw[1] << 8)

    def write(self, start: int, data: bytes) -> None:
        if start == REG_CDB_WRITE:
            self._handle_cdb(bytes(data))
            return
        for i, value in enumerate(data):
            self.mem[start + i] = value
        if start == REG_STREAM:
            self.stream_on = bool(data and data[0])
            self.mem[REG_STATUS] = 0x01 if self.stream_on else 0x00
            opcode = 0x0134 if self.stream_on else 0x0135
            self.tap_frames.append(b"\xAA" + opcode.to_bytes(2, "big") + b"\x01")

    def _publish_reply(self) -> None:
        for i, value in enumerate(self.cdb_reply):
            self.mem[REG_CDB_READ + i] = value

    def _handle_cdb(self, frame: bytes) -> None:
        parsed = contract.parse_cdb_frame(frame)
        if parsed is None:
            # 帧本身坏了：按「长度/格式无效 0x13」回一帧
            self.cdb_reply = contract.build_cdb_frame(0x0000, b"\x13")
            self._publish_reply()
            return
        cmd = int(parsed["cmd"])
        if cmd == 0x0013:
            payload = bytes(FIRMWARE) + self.uptime_s.to_bytes(4, "big") + self.read(REG_TEMP, 2)
        elif cmd == 0x0010:
            payload = b"\x00"   # 跳转成功应答；真机由 Boot 决定是否真的跳
        else:
            payload = b"\x02"   # 未知命令
        self.cdb_reply = contract.build_cdb_frame(cmd, payload, int(parsed["counter"]))
        self._publish_reply()
