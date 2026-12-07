"""页面与工具脚本的冒烟测试：保证 CI 里的站点生成、状态汇总、缺陷单演练不悄悄坏掉。"""

from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

import allure
import pytest
import yaml

ROOT = Path(__file__).resolve().parent.parent


def run(script: str, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(
        [sys.executable, str(ROOT / "tools" / script), *args],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        # Windows 的英文 runner 默认 cp1252，脚本里的中文 print 会直接崩；
        # 显式要求子进程用 UTF-8，顺带验证脚本自己的 console_utf8 兜底是否生效。
        env={**os.environ, "PYTHONIOENCODING": "utf-8"},
    )


def write_run(pages: Path, run_no: int, **payload) -> None:
    target = pages / "reports" / str(run_no)
    target.mkdir(parents=True, exist_ok=True)
    data = {"run": run_no, **payload}
    (target / "ci-status.json").write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")


def fake_report(path: Path, total: int = 90, passed: int = 83, skipped: int = 7) -> Path:
    path.mkdir(parents=True, exist_ok=True)
    (path / "index.html").write_text("<html><body>allure</body></html>", encoding="utf-8")
    widgets = path / "widgets"
    widgets.mkdir(exist_ok=True)
    (widgets / "summary.json").write_text(
        json.dumps({"statistic": {"total": total, "passed": passed, "failed": 0, "broken": 0,
                                  "skipped": skipped}, "time": {"duration": 12345}},
                   ensure_ascii=False),
        encoding="utf-8",
    )
    return path


@pytest.mark.slow
@allure.title("站点生成：首页、趋势页与归档报告")
def test_build_pages_creates_index_trend_and_report(workdir: Path) -> None:
    pages = workdir / "pages"
    write_run(pages, 1, gate="failure",
              static={"ok": False, "total": 21, "errors": 2, "warnings": 3, "baselined": 16},
              tests=None, sha="aaaa1111")
    write_run(pages, 2, gate="success",
              static={"ok": True, "total": 23, "errors": 0, "warnings": 1, "baselined": 16},
              tests={"total": 90, "passed": 83, "failed": 0, "skipped": 7, "pass_rate": 0.9222},
              sha="bbbb2222")

    report = fake_report(workdir / "report")
    status = workdir / "status.json"
    status.write_text(json.dumps({
        "run": 3, "gate": "success", "sha": "cccc3333",
        "static": {"ok": True, "total": 23, "errors": 0, "warnings": 1, "baselined": 16},
        "tests": {"total": 90, "passed": 90, "failed": 0, "skipped": 0, "pass_rate": 1.0},
    }, ensure_ascii=False), encoding="utf-8")

    out = workdir / "site"
    result = run("build_pages.py", "--run", "3", "--sha", "cccc3333", "--pages", str(pages),
                 "--report", str(report), "--status", str(status), "--out", str(out))
    assert result.returncode == 0, result.stderr

    index = (out / "index.html").read_text(encoding="utf-8")
    trend = (out / "trend" / "index.html").read_text(encoding="utf-8")
    data = json.loads((out / "trend" / "data.json").read_text(encoding="utf-8"))

    assert len(data) == 3                                  # 三次构建都在台账里
    assert data[-1]["run"] == 3                            # 最新一次在最后
    assert "./reports/3/" in index                         # 首页指向最新报告
    assert "静态未通过" in trend                            # 失败那次没有被藏起来
    assert 'rx="2"' in trend                               # 柱状图真的画了
    assert "polyline" in trend                             # 通过率折线也在
    assert (out / "reports" / "3" / "index.html").is_file()
    assert (out / "reports" / "3" / "ci-status.json").is_file()


@allure.title("站点生成：报告缺失时仍出站")
def test_build_pages_survives_missing_report(workdir: Path) -> None:
    """静态检查就把门禁拦下时没有报告，站点仍要生成（只是没有报告可点）。"""
    status = workdir / "status.json"
    status.write_text(json.dumps({"run": 9, "gate": "failure",
                                  "static": {"ok": False, "total": 25, "errors": 2,
                                             "warnings": 1, "baselined": 16}},
                                 ensure_ascii=False), encoding="utf-8")
    out = workdir / "site"
    result = run("build_pages.py", "--run", "9", "--report", str(workdir / "nope"),
                 "--status", str(status), "--out", str(out))
    assert result.returncode == 0, result.stderr
    assert "静态未通过" in (out / "index.html").read_text(encoding="utf-8")


@allure.title("门禁结果汇总：静态计数与用例通过率")
def test_ci_status_collects_static_and_tests(workdir: Path) -> None:
    report = fake_report(workdir / "report")
    static = workdir / "gate-static.json"
    static.write_text(json.dumps({"ok": True, "total": 23, "errors": 0, "warnings": 1,
                                  "baselined": 16, "cppcheck": {"available": False}}), encoding="utf-8")
    out = workdir / "ci-status.json"
    result = run("ci_status.py", "--run", "7", "--sha", "abc123def456", "--branch", "main",
                 "--gate-result", "success", "--report-dir", str(report),
                 "--static", str(static), "--out", str(out))
    assert result.returncode == 0, result.stderr
    data = json.loads(out.read_text(encoding="utf-8"))
    assert data["run"] == "7"
    assert data["sha"] == "abc123def456"
    assert data["gate"] == "success"
    assert data["static"]["baselined"] == 16
    assert data["tests"]["total"] == 90
    assert data["tests"]["pass_rate"] == round(83 / 90, 4)


@allure.title("缺陷单演练：不建单也能预览")
def test_open_baseline_issues_dry_run(workdir: Path) -> None:
    preview = workdir / "defect-issues.md"
    result = run("open_baseline_issues.py", "--repo", "owner/repo", "--preview", str(preview))
    assert result.returncode == 0, result.stderr
    text = preview.read_text(encoding="utf-8")
    gate = yaml.safe_load((ROOT / "config" / "gate.yaml").read_text(encoding="utf-8"))
    defects = gate["defects"]
    assert len(defects) >= 5
    for defect in defects:
        assert defect["id"] in text
    assert "验收标准" in text


@allure.title("Issue 模板与 CI 工作流 YAML 合法")
def test_github_templates_are_valid_yaml() -> None:
    for name in ("defect.yml", "config.yml"):
        data = yaml.safe_load((ROOT / ".github" / "ISSUE_TEMPLATE" / name).read_text(encoding="utf-8"))
        assert isinstance(data, dict)
    workflow = yaml.safe_load((ROOT / ".github" / "workflows" / "ci.yml").read_text(encoding="utf-8"))
    jobs = workflow["jobs"]
    assert {"static", "gate", "publish", "comment", "windows"} <= set(jobs)
    publish = jobs["publish"]
    assert publish["needs"] == ["gate"]
    assert "always()" in publish["if"]
