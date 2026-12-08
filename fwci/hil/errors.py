"""HIL 层异常类型。

分成四类，是为了让失败信息直接指向「该查哪一段」：
台架没准备好、设备不响应、总线坏了、配置写错了。
"""

from __future__ import annotations


class HilError(Exception):
    """HIL 层所有异常的基类。"""


class BenchNotReady(HilError):
    """台架或 DUT 没进入可测试状态（上电失败、版本读不到、状态有故障位）。"""


class DeviceTimeout(HilError):
    """设备在规定时间内没有给出有效应答（CDB 邮件箱最常见）。"""


class BusError(HilError):
    """I2C 总线错误：重试用尽或恢复失败。"""


class BenchConfigError(HilError):
    """bench.yaml 缺失字段或取值非法。"""
