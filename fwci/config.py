"""配置加载：判定标准全部来自 YAML，不在代码里写死。"""

from __future__ import annotations

import os
import re
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
from typing import Any

import yaml

PROJECT_ROOT = Path(__file__).resolve().parent.parent
GATE_FILE = "config/gate.yaml"
ALLURE_FILE = "config/allure.yml"


class ConfigError(RuntimeError):
    """配置缺失或格式错误。"""


def _read_yaml(path: Path) -> dict[str, Any]:
    if not path.is_file():
        raise ConfigError(f"找不到配置文件：{path}")
    try:
        data = yaml.safe_load(path.read_text(encoding="utf-8"))
    except yaml.YAMLError as exc:  # pragma: no cover - 配置写错时的友好提示
        raise ConfigError(f"YAML 解析失败：{path}\n{exc}") from exc
    if not isinstance(data, dict):
        raise ConfigError(f"配置文件顶层必须是映射：{path}")
    return data


@dataclass(frozen=True)
class FirmwarePaths:
    """被检查的两个固件工程目录。"""

    boot: Path
    app: Path
    source: str  # "live" 用户指定 | "snapshot" 仓库内快照

    @property
    def ok(self) -> bool:
        return self.boot.is_dir() and self.app.is_dir()

    def describe(self) -> str:
        tag = "实仓" if self.source == "live" else "快照"
        return f"{tag}：boot={self.boot} app={self.app}"


def _env_path(name: str) -> Path | None:
    raw = os.environ.get(name, "").strip()
    return Path(raw) if raw else None


def resolve_paths(gate: dict[str, Any], root: Path) -> FirmwarePaths:
    """按 环境变量 → gate.yaml → 仓库快照 的顺序定位固件源码。"""
    cfg = gate.get("firmware") or {}
    boot = _env_path("FW_BOOT_DIR") or cfg.get("boot_dir")
    app = _env_path("FW_APP_DIR") or cfg.get("app_dir")
    snap = root / "fixtures" / "snapshot"
    if boot and app:
        # 环境变量里也可能是快照目录（`fwci gate` 会把自己的解析结果传下去），
        # 这种情况仍算「快照」，报告里不要误写成实仓。
        in_snapshot = Path(boot).resolve().is_relative_to((snap / "boot").resolve())
        return FirmwarePaths(Path(boot), Path(app), "snapshot" if in_snapshot else "live")
    return FirmwarePaths(snap / "boot", snap / "app", "snapshot")


@dataclass(frozen=True)
class Settings:
    gate: dict[str, Any]
    allure: dict[str, Any]
    paths: FirmwarePaths
    root: Path = PROJECT_ROOT

    # ---- 门禁阈值 ---------------------------------------------------------
    @property
    def static_cfg(self) -> dict[str, Any]:
        return self.gate.get("static") or {}

    @property
    def host_cfg(self) -> dict[str, Any]:
        return self.gate.get("host") or {}

    @property
    def contract_cfg(self) -> dict[str, Any]:
        return self.gate.get("contract") or {}

    @property
    def max_violations(self) -> int:
        return int(self.contract_cfg.get("max_violations", 0))

    @property
    def known_contract_issues(self) -> list[dict[str, Any]]:
        items = self.contract_cfg.get("known_issues") or []
        return [i for i in items if isinstance(i, dict) and i.get("id")]

    def contract_issue_for(self, check: str, text: str) -> dict[str, Any] | None:
        """这条契约问题是否已登记在 known_issues 里。"""
        for item in self.known_contract_issues:
            if item.get("check") not in (None, check):
                continue
            pattern = item.get("match")
            if pattern and not re.search(pattern, text):
                continue
            return item
        return None

    @property
    def cppcheck_cfg(self) -> dict[str, Any]:
        return self.gate.get("cppcheck") or {}

    @property
    def max_errors(self) -> int:
        return int(self.static_cfg.get("max_errors", 0))

    @property
    def max_warnings(self) -> int:
        return int(self.static_cfg.get("max_warnings", 0))

    # ---- 已知缺陷 / 豁免 ---------------------------------------------------
    @property
    def defects(self) -> list[dict[str, Any]]:
        items = self.gate.get("defects") or []
        return [d for d in items if isinstance(d, dict) and d.get("id")]

    @property
    def defect_ids(self) -> frozenset[str]:
        return frozenset(d["id"] for d in self.defects)

    def defect_by_id(self, defect_id: str) -> dict[str, Any] | None:
        for d in self.defects:
            if d["id"] == defect_id:
                return d
        return None

    def defect_for(self, finding: Any) -> dict[str, Any] | None:
        """这条静态问题是否属于已知缺陷基线。"""
        for d in self.defects:
            if d.get("rule") not in (None, finding.rule):
                continue
            if d.get("file") and d["file"] != finding.rel:
                continue
            if d.get("line") is not None and finding.line != int(d["line"]):
                continue
            pattern = d.get("match")
            if pattern and not re.search(pattern, finding.message):
                continue
            return d
        return None

    @property
    def waivers(self) -> list[dict[str, Any]]:
        return [w for w in (self.gate.get("waivers") or []) if isinstance(w, dict)]

    def rule_enabled(self, rule_id: str) -> bool:
        disabled = set(self.static_cfg.get("disabled_rules") or [])
        return rule_id not in disabled

    def is_waived(self, rule_id: str, rel_path: str, line: int | None) -> bool:
        for w in self.waivers:
            if w.get("rule") not in (None, rule_id):
                continue
            if w.get("file") not in (None, rel_path):
                continue
            wline = w.get("line")
            if wline is not None and line is not None and int(wline) != int(line):
                continue
            return True
        return False

    # ---- Allure ------------------------------------------------------------
    @property
    def report_cfg(self) -> dict[str, Any]:
        return self.allure.get("report") or {}

    @property
    def categories(self) -> list[dict[str, Any]]:
        return [c for c in (self.allure.get("categories") or []) if isinstance(c, dict)]

    @property
    def language(self) -> str:
        return str(self.report_cfg.get("language", "zh"))


def load_settings(root: Path | None = None) -> Settings:
    """读取配置；每次调用都重新读盘，保证改了 YAML 立刻生效。"""
    base = Path(root) if root else PROJECT_ROOT
    gate_path = base / GATE_FILE
    allure_path = base / ALLURE_FILE
    gate = _read_yaml(gate_path)
    allure = _read_yaml(allure_path) if allure_path.is_file() else {}
    return Settings(gate=gate, allure=allure, paths=resolve_paths(gate, base), root=base)


@lru_cache(maxsize=4)
def cached_settings(root_str: str | None = None) -> Settings:
    return load_settings(Path(root_str) if root_str else None)
