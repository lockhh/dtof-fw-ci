"""可选的 cppcheck 集成。

仓库里的静态规则是纯 Python 实现的（不依赖外部工具，CI 上零安装），
cppcheck 属于「锦上添花」：本机或 CI 装了就用，没装就跳过并说明原因。
"""

from __future__ import annotations

import re
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

from .config import Settings
from .rules import Finding

_LINE_RE = re.compile(r"^(?P<file>[^:]+):(?P<line>\d+):(?P<severity>\w+):(?P<id>[^:]+):(?P<msg>.*)$")


@dataclass
class CppcheckResult:
    available: bool
    command: str
    findings: list[Finding]
    detail: str = ""


def find_cppcheck() -> str | None:
    for name in ("cppcheck", "cppcheck.exe"):
        found = shutil.which(name)
        if found:
            return found
    for candidate in (r"C:\Program Files\Cppcheck\cppcheck.exe", "/usr/bin/cppcheck", "/usr/local/bin/cppcheck"):
        if Path(candidate).is_file():
            return candidate
    return None


def _to_finding(settings: Settings, line: str) -> Finding | None:
    match = _LINE_RE.match(line.strip())
    if not match:
        return None
    raw = Path(match.group("file"))
    try:
        rel = raw.resolve().relative_to(settings.paths.boot.parent).as_posix()
    except ValueError:
        rel = raw.as_posix()
    severity = match.group("severity").lower()
    if severity in {"error", "warning"}:
        level = severity
    else:
        level = "info"
    return Finding(
        rule=f"cppcheck:{match.group('id').strip()}",
        severity=level,
        rel=rel,
        line=int(match.group("line")),
        message=match.group("msg").strip(),
        hint="cppcheck 的检查结果；确认是误报可写进 gate.yaml 的 waivers。",
    )


def run_cppcheck(settings: Settings) -> CppcheckResult:
    cfg = settings.cppcheck_cfg
    enabled = str(cfg.get("enabled", "auto")).lower()
    if enabled in {"false", "0", "no", "off"}:
        return CppcheckResult(False, "", [], "cppcheck 已在 config/gate.yaml 中禁用")
    binary = find_cppcheck()
    if binary is None:
        return CppcheckResult(False, "", [], "没有找到 cppcheck，跳过（纯 Python 规则仍然生效）")

    args = list(cfg.get("args") or [])
    if not args:
        args = ["--enable=warning,performance,portability", "--inline-suppr", "--suppress=missingIncludeSystem"]
    includes = [f"-I{settings.paths.boot}", f"-I{settings.paths.app}"]
    cmd = [binary, *args, "--template={file}:{line}:{severity}:{id}:{message}", *includes]
    for directory in (settings.paths.boot, settings.paths.app):
        if not directory.is_dir():
            continue
        for pattern in ("**/*.c", "**/*.h"):
            cmd.extend(str(p) for p in directory.glob(pattern))
    if len(cmd) <= len(args) + len(includes) + 1:
        return CppcheckResult(False, binary, [], "没有源文件可检查")

    try:
        proc = subprocess.run(
            cmd,
            cwd=str(settings.root),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=int(cfg.get("timeout_s", 300)),
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        return CppcheckResult(False, binary, [], f"cppcheck 执行失败：{exc}")

    findings = [f for f in (_to_finding(settings, line) for line in proc.stdout.splitlines()) if f]
    return CppcheckResult(True, binary, findings, proc.stdout[-2000:])
