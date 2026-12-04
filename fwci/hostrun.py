"""调用 host/run_host_tests.py，把 C 语言主机测试的结果翻译成 pytest 用例。

设计要点：
- runner 不存在时返回空列表 → pytest 自动 skip，整个仓库仍然可跑。
- runner 用 JSON Lines 输出，一行一个 case；解析失败不会抛异常，只记录诊断信息。
"""

from __future__ import annotations

import json
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from .config import Settings

RUNNER_REL = Path("host") / "run_host_tests.py"
RESULTS_REL = Path("build") / "host-results.json"


@dataclass
class HostReport:
    """一次主机测试的完整结果。"""

    cases: list[dict[str, Any]] = field(default_factory=list)
    stdout: str = ""
    stderr: str = ""
    returncode: int | None = None
    skipped_reason: str = ""
    compile_log: str = ""

    @property
    def ran(self) -> bool:
        return not self.skipped_reason

    @property
    def passed(self) -> int:
        return sum(1 for c in self.cases if c.get("status") == "pass")

    @property
    def failed(self) -> int:
        return sum(1 for c in self.cases if c.get("status") == "fail")

    @property
    def skipped(self) -> int:
        return sum(1 for c in self.cases if c.get("status") == "skip")

    @property
    def pass_rate(self) -> float:
        total = self.passed + self.failed
        return 1.0 if total == 0 else self.passed / total


def run_host_tests(settings: Settings, timeout_s: float | None = None) -> HostReport:
    """执行主机单元测试。runner 缺失时返回带 skipped_reason 的空报告。"""
    root = settings.root
    runner = root / RUNNER_REL
    if not runner.is_file():
        return HostReport(skipped_reason=f"没有找到 {RUNNER_REL.as_posix()}，跳过主机单元测试")

    out_path = root / RESULTS_REL
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.exists():
        out_path.unlink()

    cmd = [
        sys.executable, str(runner),
        "--boot-dir", str(settings.paths.boot),
        "--app-dir", str(settings.paths.app),
        "--json", str(out_path),
    ]
    gcc = settings.host_cfg.get("gcc")
    if gcc:
        cmd += ["--gcc", str(gcc)]
    timeout = timeout_s or float(settings.host_cfg.get("timeout_s", 120))

    try:
        proc = subprocess.run(
            cmd, cwd=str(root), capture_output=True, text=True,
            timeout=timeout, encoding="utf-8", errors="replace",
        )
    except subprocess.TimeoutExpired as exc:
        return HostReport(
            skipped_reason="",
            stdout=(exc.stdout or "") if isinstance(exc.stdout, str) else "",
            stderr=f"主机测试超时（>{timeout:.0f}s）",
        )

    report = HostReport(
        stdout=proc.stdout or "",
        stderr=proc.stderr or "",
        returncode=proc.returncode,
    )
    report.cases = _parse_cases(out_path, report.stdout)
    report.compile_log = _parse_compile_log(report.stdout, report.stderr)
    if not report.cases and proc.returncode != 0:
        report.skipped_reason = ""
    return report


def _parse_cases(out_path: Path, stdout: str) -> list[dict[str, Any]]:
    """优先读 --json 文件，其次从 stdout 里捡 JSON 行。"""
    if out_path.is_file():
        try:
            data = json.loads(out_path.read_text(encoding="utf-8"))
            if isinstance(data, dict) and isinstance(data.get("cases"), list):
                return [c for c in data["cases"] if isinstance(c, dict) and c.get("case")]
            if isinstance(data, list):
                return [c for c in data if isinstance(c, dict) and c.get("case")]
        except (json.JSONDecodeError, OSError):
            pass

    cases: list[dict[str, Any]] = []
    for line in stdout.splitlines():
        line = line.strip()
        if not (line.startswith("{") and line.endswith("}")):
            continue
        try:
            item = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(item, dict) and item.get("case"):
            cases.append(item)
    return cases


def _parse_compile_log(stdout: str, stderr: str) -> str:
    """把编译错误挑出来，方便直接贴在报告里。"""
    interesting = ("error:", "undefined reference", "No such file", "cannot find")
    lines = [
        line for line in (stdout + "\n" + stderr).splitlines()
        if any(token in line for token in interesting)
    ]
    return "\n".join(lines[:40])
