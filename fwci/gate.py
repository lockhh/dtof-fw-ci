"""静态门禁：先跑规则，再根据 gate.yaml 的阈值决定放不放行。

这是「先静态、后测试」这个顺序的落点：`fwci gate` 一旦在这里判定不通过，
就不会继续执行 pytest，避免让有明确缺陷的代码浪费后面的编译与测试时间。
"""

from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path

from .config import Settings
from .cppcheck import CppcheckResult, run_cppcheck
from .firmware import Firmware
from .rules import Finding, run_rules, split_expected


@dataclass
class StaticGate:
    """一次静态检查的完整结论。"""

    findings: list[Finding]
    expected: dict[str, list[Finding]]
    unexpected: list[Finding]
    ok: bool
    reasons: list[str] = field(default_factory=list)
    cppcheck: CppcheckResult | None = None

    @property
    def errors(self) -> int:
        return sum(1 for f in self.unexpected if f.severity == "error")

    @property
    def warnings(self) -> int:
        return sum(1 for f in self.unexpected if f.severity == "warning")

    @property
    def baselined(self) -> int:
        return sum(len(items) for items in self.expected.values())

    def as_dict(self) -> dict[str, object]:
        return {
            "ok": self.ok,
            "total": len(self.findings),
            "errors": self.errors,
            "warnings": self.warnings,
            "baselined": self.baselined,
            "reasons": self.reasons,
            "cppcheck": {
                "available": bool(self.cppcheck and self.cppcheck.available),
                "detail": self.cppcheck.detail if self.cppcheck else "",
            },
            "unexpected": [f.as_dict() for f in self.unexpected],
            "baseline": {key: [f.as_dict() for f in items] for key, items in self.expected.items()},
        }

    def headline(self) -> str:
        state = "通过" if self.ok else "未通过"
        return (
            f"静态检查{state}：共 {len(self.findings)} 条问题"
            f"（error {self.errors} / warning {self.warnings}，"
            f"已登记基线 {self.baselined} 条已折抵）"
        )

    def table(self) -> str:
        """按严重级别排好的纯文本表格，方便直接贴进 CI 日志。"""
        if not self.findings:
            return "（没有发现问题）"
        rows = ["严重级别  规则                              位置                              问题"]
        order = {"error": 0, "warning": 1, "info": 2}
        for finding in sorted(self.findings, key=lambda f: (order.get(f.severity, 9), f.rel, f.line)):
            rows.append(
                f"{finding.severity:<9} {finding.rule:<33} "
                f"{finding.rel + ':' + str(finding.line):<33} {finding.message}"
            )
        return "\n".join(rows)


def evaluate(settings: Settings, findings: list[Finding]) -> StaticGate:
    expected, unexpected = split_expected(findings, settings)
    reasons: list[str] = []
    errors = sum(1 for f in unexpected if f.severity == "error")
    warnings = sum(1 for f in unexpected if f.severity == "warning")
    if errors > settings.max_errors:
        reasons.append(
            f"未登记的 error 有 {errors} 条，超过上限 {settings.max_errors} 条"
            f"（修掉它，或把确实要留的写进 config/gate.yaml 的 defects 基线）"
        )
    if warnings > settings.max_warnings:
        reasons.append(f"未登记的 warning 有 {warnings} 条，超过上限 {settings.max_warnings} 条")
    return StaticGate(
        findings=findings,
        expected=expected,
        unexpected=unexpected,
        ok=not reasons,
        reasons=reasons,
    )


def run_static_gate(settings: Settings, firmware: Firmware, with_cppcheck: bool = True) -> StaticGate:
    findings = run_rules(firmware, settings)
    gate = evaluate(settings, findings)
    if with_cppcheck:
        result = run_cppcheck(settings)
        gate.cppcheck = result
        if result.available and result.findings:
            merged = evaluate(settings, findings + result.findings)
            merged.cppcheck = result
            return merged
    return gate


def write_summary(path: Path, gate: StaticGate, extra: dict | None = None) -> Path:
    payload = gate.as_dict()
    if extra:
        payload.update(extra)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")
    return path
