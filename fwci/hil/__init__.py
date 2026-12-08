"""硬件在环（HIL）层：台架抽象、设备驱动与主机侧协议。

这一层只在 `--bench` 指定台架配置时启用；默认门禁（静态 + 主机单测 + 契约）不依赖它。
"""

from __future__ import annotations

__all__ = ["__version__"]

__version__ = "0.1.0"
