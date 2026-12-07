"""生成 GitHub Pages 站点：首页（最近构建）+ 趋势页 + 本次报告。

为什么不用 Allure 自带的趋势图就够了？
* Allure 的趋势图只在单份报告内部跨「构建」叠加，需要 history 缓存串起来；
  它不会把「静态检查失败、根本没生成报告」的那几次也算进去。
* 这里另外做一份跨 run 的台账：每个 run 一行，静态 error/warning、用例通过率、
  门禁结论都记下来，失败的那次也留在页面上。

用法（CI 里由 publish job 调用）：

    python tools/build_pages.py --run 7 --sha abc123 --pages pages-work \
        --report build/allure-report --status build/ci-status.json --out public

`--pages` 指向 gh-pages 分支的工作树（历史报告都在里面），没有就传空。
"""

from __future__ import annotations

import argparse
import json
import shutil
from datetime import datetime, timezone
from html import escape
from pathlib import Path

from console_utf8 import enable

enable()

COLORS = {
    "bg": "#0b1b33",
    "panel": "#13294a",
    "line": "#23406b",
    "text": "#e6f1ff",
    "muted": "#8ea2c6",
    "accent": "#22d3ee",
    "ok": "#34d399",
    "warn": "#f59e0b",
    "bad": "#f87171",
    "skip": "#64748b",
}

MARK = (
    '<svg class="mark" viewBox="0 0 48 48" aria-hidden="true">'
    '<circle cx="24" cy="24" r="23" fill="#0b1b33" stroke="#22d3ee" stroke-width="2"/>'
    '<circle cx="24" cy="24" r="14" fill="none" stroke="#22d3ee" stroke-width="2" opacity=".7"/>'
    '<circle cx="24" cy="24" r="6" fill="none" stroke="#22d3ee" stroke-width="2" opacity=".5"/>'
    '<path d="M24 2v8M24 38v8M2 24h8M38 24h8" stroke="#22d3ee" stroke-width="2"/>'
    '<circle cx="24" cy="24" r="3" fill="#f59e0b"/>'
    "</svg>"
)


def load_json(path: Path) -> dict | None:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def _fmt_time(value) -> str:
    """统一时间显示：ISO 串截到秒；Allure summary 里的毫秒 epoch 也转成 UTC 时间。"""
    if value is None or value == "":
        return "-"
    text = str(value)
    if text.isdigit():
        seconds = int(text[:10])
        return datetime.fromtimestamp(seconds, tz=timezone.utc).strftime("%Y-%m-%d %H:%M:%S")
    return text[:19].replace("T", " ")


def collect_rows(pages_dir: Path | None, current: dict, extra_status: Path | None) -> list[dict]:
    """把历史 run 与本次 run 合成一张表，按 run 号升序。"""
    rows: dict[int, dict] = {}

    if pages_dir and pages_dir.is_dir():
        for status_file in sorted(pages_dir.glob("reports/*/ci-status.json")):
            data = load_json(status_file)
            if data and data.get("run"):
                rows[int(data["run"])] = data
        for summary_file in sorted(pages_dir.glob("reports/*/widgets/summary.json")):
            run_text = summary_file.parent.parent.name
            if not run_text.isdigit():
                continue
            run = int(run_text)
            if run in rows:
                continue
            summary = load_json(summary_file) or {}
            stat = summary.get("statistic") or {}
            total = int(stat.get("total") or 0)
            passed = int(stat.get("passed") or 0)
            rows[run] = {
                "run": run,
                "gate": "success",
                "generated_at": (summary.get("time") or {}).get("start"),
                "static": None,
                "tests": {
                    "total": total,
                    "passed": passed,
                    "failed": int(stat.get("failed") or 0) + int(stat.get("broken") or 0),
                    "skipped": int(stat.get("skipped") or 0),
                    "pass_rate": round(passed / total, 4) if total else None,
                },
            }

    if extra_status and extra_status.is_file():
        data = load_json(extra_status)
        if data and data.get("run"):
            rows[int(data["run"])] = data
    if current.get("run"):
        rows[int(current["run"])] = current
    return [rows[key] for key in sorted(rows)]


def run_state(row: dict) -> tuple[str, str]:
    """返回 (状态文案, 颜色)。"""
    static = row.get("static") if isinstance(row.get("static"), dict) else {}
    tests = row.get("tests") if isinstance(row.get("tests"), dict) else {}
    if static.get("ok") is False:
        return "静态未通过", COLORS["warn"]
    if tests.get("failed"):
        return f"用例失败 {tests['failed']}", COLORS["bad"]
    if row.get("gate") in {"failure", "failed", "cancelled"}:
        return "门禁未通过", COLORS["bad"]
    return "通过", COLORS["ok"]


def fmt(value, default="-"):
    return default if value is None else value


def chart_svg(rows: list[dict]) -> str:
    """堆叠柱状图：通过 / 失败 / 跳过；顶部叠加通过率折线。"""
    if not rows:
        return ""
    width, height = 940, 260
    pad_left, pad_right, pad_top, pad_bottom = 44, 16, 16, 34
    plot_w = width - pad_left - pad_right
    plot_h = height - pad_top - pad_bottom
    counts = []
    for row in rows:
        tests = row.get("tests") or {}
        counts.append(
            (
                int(tests.get("passed") or 0),
                int(tests.get("failed") or 0),
                int(tests.get("skipped") or 0),
            )
        )
    max_total = max((sum(item) for item in counts), default=1) or 1
    slot = plot_w / max(len(rows), 1)
    bar_w = min(38.0, slot * 0.62)

    parts = [
        f'<svg class="chart" viewBox="0 0 {width} {height}" role="img" aria-label="最近构建用例结果趋势">',
        f'<rect x="0" y="0" width="{width}" height="{height}" fill="{COLORS["panel"]}" rx="12"/>',
    ]
    # 横向网格
    for step in range(5):
        value = max_total * step / 4
        y = pad_top + plot_h - plot_h * step / 4
        parts.append(
            f'<line x1="{pad_left}" y1="{y:.1f}" x2="{width - pad_right}" y2="{y:.1f}" '
            f'stroke="{COLORS["line"]}" stroke-width="1"/>'
        )
        parts.append(
            f'<text x="{pad_left - 8}" y="{y + 4:.1f}" fill="{COLORS["muted"]}" '
            f'font-size="10" text-anchor="end">{int(round(value))}</text>'
        )

    rate_points = []
    for index, row in enumerate(rows):
        passed, failed, skipped = counts[index]
        total = passed + failed + skipped
        x = pad_left + slot * index + (slot - bar_w) / 2
        cursor = pad_top + plot_h
        for value, color in ((skipped, COLORS["skip"]), (failed, COLORS["bad"]), (passed, COLORS["ok"])):
            if value <= 0:
                continue
            h = plot_h * value / max_total
            cursor -= h
            parts.append(
                f'<rect x="{x:.1f}" y="{cursor:.1f}" width="{bar_w:.1f}" height="{h:.1f}" '
                f'fill="{color}" opacity="0.9" rx="2"/>'
            )
        label = row.get("run")
        parts.append(
            f'<text x="{pad_left + slot * index + slot / 2:.1f}" y="{height - 12}" '
            f'fill="{COLORS["muted"]}" font-size="10" text-anchor="middle">#{label}</text>'
        )
        rate = (row.get("tests") or {}).get("pass_rate")
        if rate is not None:
            rate_points.append(
                (pad_left + slot * index + slot / 2, pad_top + plot_h * (1 - float(rate)))
            )

    if len(rate_points) > 1:
        points = " ".join(f"{x:.1f},{y:.1f}" for x, y in rate_points)
        parts.append(
            f'<polyline points="{points}" fill="none" stroke="{COLORS["accent"]}" '
            'stroke-width="2" stroke-dasharray="5 4"/>'
        )
    for x, y in rate_points:
        parts.append(
            f'<circle cx="{x:.1f}" cy="{y:.1f}" r="3" fill="{COLORS["accent"]}"/>'
        )
    parts.append("</svg>")
    return "".join(parts)


def trend_table(rows: list[dict], latest_run: int | None) -> str:
    head = (
        "<tr><th>#</th><th>结论</th><th>静态</th><th>用例</th><th>通过率</th>"
        "<th>提交</th><th>时间</th><th>链接</th></tr>"
    )
    body = []
    for row in reversed(rows):
        text, color = run_state(row)
        static = row.get("static") or {}
        tests = row.get("tests") or {}
        static_text = (
            f"error {fmt(static.get('errors'))} · warning {fmt(static.get('warnings'))}"
            if static
            else "-"
        )
        tests_text = (
            f"{fmt(tests.get('passed'))}/{fmt(tests.get('total'))} 通过"
            if tests
            else "未生成报告"
        )
        rate = tests.get("pass_rate")
        rate_text = f"{rate * 100:.1f}%" if isinstance(rate, (int, float)) else "-"
        run = row.get("run")
        link = f'<a href="./reports/{run}/">报告</a>'
        if row.get("run_url"):
            link += f' · <a href="{escape(str(row["run_url"]))}">日志</a>'
        latest = ' class="latest"' if run == latest_run else ""
        body.append(
            f"<tr{latest}><td>#{run}</td>"
            f'<td><span class="dot" style="background:{color}"></span>{text}</td>'
            f"<td>{static_text}</td><td>{tests_text}</td><td>{rate_text}</td>"
            f'<td><code>{escape(str(row.get("sha") or "-"))}</code></td>'
            f'<td>{escape(_fmt_time(row.get("generated_at")))}</td>'
            f"<td>{link}</td></tr>"
        )
    return f'<table class="grid"><thead>{head}</thead><tbody>{"".join(body)}</tbody></table>'


PAGE_CSS = f"""
:root{{color-scheme:dark}}
*{{box-sizing:border-box}}
body{{margin:0;background:{COLORS['bg']};color:{COLORS['text']};
  font:15px/1.6 -apple-system,"Segoe UI","Microsoft YaHei",system-ui,sans-serif}}
.wrap{{max-width:1000px;margin:0 auto;padding:28px 20px 60px}}
header{{display:flex;gap:14px;align-items:center;margin-bottom:8px}}
.mark{{width:44px;height:44px;flex:0 0 44px}}
h1{{font-size:22px;margin:0}}
.sub{{color:{COLORS['muted']};margin:2px 0 22px;font-size:13px}}
a{{color:{COLORS['accent']};text-decoration:none}}
a:hover{{text-decoration:underline}}
.cards{{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:14px;margin:18px 0 26px}}
.card{{background:{COLORS['panel']};border:1px solid {COLORS['line']};border-radius:12px;padding:14px 16px}}
.card .k{{color:{COLORS['muted']};font-size:12px;letter-spacing:.04em}}
.card .v{{font-size:26px;font-weight:600;margin-top:4px}}
.card .h{{color:{COLORS['muted']};font-size:12px;margin-top:2px}}
.bar{{display:flex;gap:10px;flex-wrap:wrap;margin:0 0 26px}}
.btn{{display:inline-block;padding:9px 16px;border-radius:9px;border:1px solid {COLORS['line']};
  background:{COLORS['panel']};font-size:14px}}
.btn.primary{{background:{COLORS['accent']};border-color:{COLORS['accent']};color:#04202b;font-weight:600}}
table.grid{{width:100%;border-collapse:collapse;background:{COLORS['panel']};
  border:1px solid {COLORS['line']};border-radius:12px;overflow:hidden;font-size:13px}}
table.grid th{{text-align:left;padding:10px 12px;color:{COLORS['muted']};font-weight:500;
  border-bottom:1px solid {COLORS['line']};white-space:nowrap}}
table.grid td{{padding:10px 12px;border-bottom:1px solid {COLORS['line']};white-space:nowrap}}
table.grid tr:last-child td{{border-bottom:none}}
table.grid tr.latest td{{background:rgba(34,211,238,.07)}}
.dot{{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:7px;vertical-align:1px}}
code{{font-family:ui-monospace,Consolas,monospace;color:{COLORS['muted']}}}
.chart{{width:100%;height:auto;margin:6px 0 22px}}
h2{{font-size:16px;margin:30px 0 10px}}
.note{{color:{COLORS['muted']};font-size:12.5px;margin-top:18px}}
footer{{margin-top:40px;color:{COLORS['muted']};font-size:12px;border-top:1px solid {COLORS['line']};padding-top:14px}}
"""


def render_page(title: str, subtitle: str, body: str) -> str:
    return f"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{escape(title)}</title>
<style>{PAGE_CSS}</style>
</head>
<body>
<div class="wrap">
<header>{MARK}<div><h1>{escape(title)}</h1><div class="sub">{escape(subtitle)}</div></div></header>
{body}
<footer>TM-SA100 固件质量门禁 · 由 dtof_fw_ci 自动生成 · 报告与日志均可从上方表格进入</footer>
</div>
</body>
</html>
"""


def build_index(rows: list[dict], latest: dict | None) -> str:
    if not rows:
        body = '<p class="note">还没有任何构建记录，先跑一次 CI。</p>'
        return render_page("TM-SA100 固件质量门禁", "等待第一次构建", body)

    latest_row = latest or rows[-1]
    run = latest_row.get("run")
    text, color = run_state(latest_row)
    tests = latest_row.get("tests") or {}
    static = latest_row.get("static") or {}
    total = fmt(tests.get("total"))
    passed = fmt(tests.get("passed"))
    rate = tests.get("pass_rate")
    cards = "".join(
        [
            f'<div class="card"><div class="k">最新构建</div><div class="v">#{run}</div>'
            f'<div class="h" style="color:{color}">{text}</div></div>',
            f'<div class="card"><div class="k">用例通过</div><div class="v">{passed}/{total}</div>'
            f'<div class="h">通过率 {f"{rate * 100:.1f}%" if isinstance(rate, (int, float)) else "-"}</div></div>',
            f'<div class="card"><div class="k">静态问题</div>'
            f'<div class="v">{fmt(static.get("errors"))}/{fmt(static.get("warnings"))}</div>'
            f'<div class="h">error / warning · 基线折抵 {fmt(static.get("baselined"))}</div></div>',
            f'<div class="card"><div class="k">构建总数</div><div class="v">{len(rows)}</div>'
            f'<div class="h">最近一次 {escape(_fmt_time(latest_row.get("generated_at")))}</div></div>',
        ]
    )
    links = (
        f'<a class="btn primary" href="./reports/{run}/">打开最新报告 #{run}</a>'
        f'<a class="btn" href="./trend/">查看趋势与历史</a>'
    )
    if latest_row.get("run_url"):
        links += f'<a class="btn" href="{escape(str(latest_row["run_url"]))}">查看本次 CI 日志</a>'
    body = (
        f'<div class="cards">{cards}</div>'
        f'<div class="bar">{links}</div>'
        f"<h2>最近构建</h2>{trend_table(rows, run)}"
        '<p class="note">只保留最近若干次报告，趋势图里的每一根柱子对应一次构建：绿=通过、红=失败、灰=跳过。</p>'
    )
    return render_page(
        "TM-SA100 固件质量门禁", "静态检查 → 测试用例 → Allure 中文报告，全流程自动执行", body
    )


def build_trend(rows: list[dict], latest_run: int | None) -> str:
    body = (
        f"<h2>用例结果（最近 {len(rows)} 次构建）</h2>"
        f"{chart_svg(rows)}"
        f"<h2>构建台账</h2>{trend_table(rows, latest_run)}"
        '<p class="note">数据源：每次构建产出的 <code>ci-status.json</code> 与 Allure 的 '
        "<code>widgets/summary.json</code>。静态检查未通过时不会进入测试，因此用例列为空。</p>"
    )
    return render_page("构建趋势", "跨构建的通过率与门禁结论", body)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="生成 Pages 站点（首页 + 趋势 + 本次报告）")
    parser.add_argument("--run", default="0")
    parser.add_argument("--sha", default="")
    parser.add_argument("--branch", default="main")
    parser.add_argument("--event", default="push")
    parser.add_argument("--run-url", default="")
    parser.add_argument("--pages", default="", help="gh-pages 分支工作树（可为空）")
    parser.add_argument("--report", default="build/allure-report")
    parser.add_argument("--status", default="build/ci-status.json")
    parser.add_argument("--out", default="public")
    parser.add_argument("--max-runs", type=int, default=40, help="趋势页最多展示多少次构建")
    args = parser.parse_args(argv)

    pages_dir = Path(args.pages) if args.pages else None
    report = Path(args.report)
    status_file = Path(args.status)
    out = Path(args.out)

    current = load_json(status_file) or {}
    if not current:
        current = {
            "run": args.run,
            "sha": args.sha[:12],
            "branch": args.branch,
            "event": args.event,
            "run_url": args.run_url,
            "gate": "unknown",
            "generated_at": datetime.now().isoformat(timespec="seconds"),
            "static": None,
            "tests": None,
        }

    run = str(current.get("run") or args.run)
    rows = collect_rows(pages_dir, current, status_file)[-args.max_runs :]

    out.mkdir(parents=True, exist_ok=True)
    if report.is_dir():
        target = out / "reports" / run
        if target.exists():
            shutil.rmtree(target, ignore_errors=True)
        shutil.copytree(report, target)
        print(f"报告已复制：{target}")
    else:
        print(f"提示：没有找到报告目录 {report}，本次不发布报告（可能静态检查就把门禁拦下了）")

    (out / "reports" / run).mkdir(parents=True, exist_ok=True)
    (out / "reports" / run / "ci-status.json").write_text(
        json.dumps(current, ensure_ascii=False, indent=2), encoding="utf-8", newline="\n"
    )

    (out / "index.html").write_text(build_index(rows, current), encoding="utf-8", newline="\n")
    trend_dir = out / "trend"
    trend_dir.mkdir(parents=True, exist_ok=True)
    (trend_dir / "index.html").write_text(build_trend(rows, current.get("run")), encoding="utf-8", newline="\n")
    (trend_dir / "data.json").write_text(
        json.dumps(rows, ensure_ascii=False, indent=2), encoding="utf-8", newline="\n"
    )
    print(f"站点已生成：{out}（共 {len(rows)} 次构建记录，本次 #{run}）")
    return 0


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
