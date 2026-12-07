"""汇总一次构建的门禁结果，写成 `build/ci-status.json`。

CI 里在 `python -m fwci.cli gate` 之后（无论成败）执行：

    python tools/ci_status.py --run "$RUN" --sha "$GITHUB_SHA" \
        --branch "$GITHUB_REF_NAME" --event "$GITHUB_EVENT_NAME" \
        --gate-result "$GATE_RESULT" --run-url "$RUN_URL"

这个文件是趋势页与 PR 评论的数据源：它只依赖磁盘上已经存在的东西，
缺哪个就记 null，不会因为报告没生成而崩掉。
"""

from __future__ import annotations

import argparse
import json
from datetime import datetime, timezone
from pathlib import Path

from console_utf8 import enable

enable()

ROOT = Path(__file__).resolve().parent.parent


def load_json(path: Path) -> dict | None:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def static_block(path: Path) -> dict | None:
    data = load_json(path)
    if not data:
        return None
    return {
        "ok": data.get("ok"),
        "total": data.get("total"),
        "errors": data.get("errors"),
        "warnings": data.get("warnings"),
        "baselined": data.get("baselined"),
        "cppcheck": (data.get("cppcheck") or {}).get("available"),
    }


def tests_block(report_dir: Path) -> dict | None:
    summary = load_json(report_dir / "widgets" / "summary.json")
    if not summary:
        return None
    stat = summary.get("statistic") or {}
    total = int(stat.get("total") or 0)
    passed = int(stat.get("passed") or 0)
    skipped = int(stat.get("skipped") or 0)
    failed = int(stat.get("failed") or 0) + int(stat.get("broken") or 0)
    return {
        "total": total,
        "passed": passed,
        "failed": failed,
        "skipped": skipped,
        "pass_rate": round(passed / total, 4) if total else None,
        "duration_ms": (summary.get("time") or {}).get("duration"),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="汇总本次门禁结果")
    parser.add_argument("--run", default="0", help="CI 运行号")
    parser.add_argument("--sha", default="")
    parser.add_argument("--branch", default="")
    parser.add_argument("--event", default="")
    parser.add_argument("--gate-result", default="", help="gate 这个 job 的结论：success/failure")
    parser.add_argument("--run-url", default="")
    parser.add_argument("--report-dir", default="build/allure-report")
    parser.add_argument("--static", default="build/gate-static.json")
    parser.add_argument("--out", default="build/ci-status.json")
    args = parser.parse_args(argv)

    root = Path.cwd() if (Path.cwd() / "config" / "gate.yaml").is_file() else ROOT
    static = static_block(root / args.static)
    tests = tests_block(root / args.report_dir)

    status = {
        "run": args.run,
        "run_url": args.run_url,
        "sha": args.sha[:12],
        "branch": args.branch,
        "event": args.event,
        "gate": args.gate_result or ("success" if static and static.get("ok") else "unknown"),
        "generated_at": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "static": static,
        "tests": tests,
    }
    out = root / args.out
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(status, ensure_ascii=False, indent=2), encoding="utf-8", newline="\n")

    def fmt(value):
        return "-" if value is None else value

    print(
        f"门禁结果已写入 {out}：run=#{status['run']} gate={status['gate']} "
        f"静态 error={fmt((static or {}).get('errors'))} warning={fmt((static or {}).get('warnings'))} "
        f"用例 {fmt((tests or {}).get('passed'))}/{fmt((tests or {}).get('total'))}"
    )
    return 0


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
