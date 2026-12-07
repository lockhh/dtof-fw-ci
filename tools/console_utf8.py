"""统一脚本的 stdin/stdout 编码。

Windows 上 Python 默认用系统代码页（英文 runner 是 cp1252）编码标准输出，
一旦向管道打印中文就会抛 UnicodeEncodeError。所有命令行脚本启动时调用
``enable()``，把 stdout/stderr 切到 UTF-8，CI 与本地行为就一致了。
"""

from __future__ import annotations

import sys


def enable(encoding: str = "utf-8") -> None:
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding=encoding, errors="replace")
        except (AttributeError, ValueError):  # 被重定向成非文本流时忽略
            pass
