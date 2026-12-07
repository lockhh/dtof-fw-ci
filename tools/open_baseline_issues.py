"""把 `config/gate.yaml` 里的基线缺陷批量开成 GitHub Issue。

设计原则：
* 默认 `--dry-run`，只打印计划、不碰网络；
* `--apply` 才真的建单，且**按缺陷编号查重**——重复跑不会开出一堆重复单；
* 需要一个能建 Issue 的 token（`GH_TOKEN` 环境变量，或 `--token`）。

本地手动用：

    set GH_TOKEN=xxx
    python tools/open_baseline_issues.py --repo lockhh/dtof-fw-ci --apply

CI 里用 `.github/workflows/open-defect-issues.yml`（workflow_dispatch 手动触发），
它拿的是仓库自带的 `GITHUB_TOKEN`，不需要另配 secret。
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

import yaml

from console_utf8 import enable

enable()

ROOT = Path(__file__).resolve().parent.parent
TEMPLATE = ROOT / ".github" / "issue_body_template.md"
API = "https://api.github.com"

LABELS = [
    {"name": "defect", "color": "f87171", "description": "固件缺陷"},
    {"name": "baseline", "color": "f59e0b", "description": "门禁已知基线（暂时被 xfail 折抵）"},
]

_IF_RE = re.compile(r"\{%\s*if\s+(\w+)\s*%\}(.*?)\{%\s*endif\s*%\}", re.S)
_VAR_RE = re.compile(r"\{\{\s*(\w+)\s*\}\}")


def render(template: str, values: dict) -> str:
    """极简模板：只支持 {% if key %}...{% endif %} 与 {{ key }}。"""

    def choose(match: re.Match) -> str:
        return match.group(2) if values.get(match.group(1)) else ""

    text = _IF_RE.sub(choose, template)
    return _VAR_RE.sub(lambda m: str(values.get(m.group(1), "")), text)


def api(method: str, url: str, token: str, payload: dict | None = None) -> tuple[int, dict]:
    data = json.dumps(payload).encode() if payload is not None else None
    request = urllib.request.Request(url, data=data, method=method)
    request.add_header("Authorization", f"Bearer {token}")
    request.add_header("Accept", "application/vnd.github+json")
    request.add_header("User-Agent", "fwci-open-issues")
    if data is not None:
        request.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            body = response.read().decode() or "{}"
            return response.status, json.loads(body)
    except urllib.error.HTTPError as exc:
        raw = exc.read().decode(errors="replace")[:400]
        return exc.code, {"error": raw}


def load_defects(path: Path) -> list[dict]:
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    defects = data.get("defects") or []
    for item in defects:
        item.setdefault("note", "")
        item.setdefault("impact", "")
        item.setdefault("title", item.get("rule", "缺陷"))
    return defects


def issue_title(defect: dict) -> str:
    return f"[基线缺陷] {defect['id']} · {defect.get('title', '')}".strip()


def ensure_labels(repo: str, token: str) -> None:
    for label in LABELS:
        status, _ = api("POST", f"{API}/repos/{repo}/labels", token, label)
        if status not in (201, 422):  # 422 = 已存在
            print(f"  ! 创建标签 {label['name']} 失败：{status}", file=sys.stderr)


def existing_issue_numbers(repo: str, token: str, defect_id: str) -> list[int]:
    """按缺陷编号找已存在的 issue（标题里带编号即可）。"""
    query = urllib.parse.quote(f'"{defect_id}" in:title repo:{repo}')
    status, data = api("GET", f"{API}/search/issues?q={query}&per_page=10", token)
    if status != 200:
        return []
    return [item["number"] for item in data.get("items", []) if defect_id in item.get("title", "")]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="按基线清单批量开缺陷单")
    parser.add_argument("--config", default="config/gate.yaml")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", ""))
    parser.add_argument("--token", default=os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN") or "")
    parser.add_argument("--apply", action="store_true", help="真的建单（默认只演练）")
    parser.add_argument("--only", action="append", default=[], help="只处理指定缺陷编号，可重复")
    parser.add_argument("--preview", default="build/defect-issues.md", help="演练时把预览写到这里")
    args = parser.parse_args(argv)

    config = Path(args.config)
    if not config.is_absolute():
        config = (Path.cwd() / config) if (Path.cwd() / config).is_file() else (ROOT / config)
    defects = load_defects(config)
    if args.only:
        wanted = set(args.only)
        defects = [item for item in defects if item["id"] in wanted]
    if not defects:
        print("没有需要处理的缺陷。")
        return 0

    template = TEMPLATE.read_text(encoding="utf-8")
    repo = args.repo
    if not repo:
        print("缺少仓库名：请给 --repo owner/repo 或设置 GITHUB_REPOSITORY。", file=sys.stderr)
        return 2
    if args.apply and not args.token:
        print("缺少 token：请设置 GH_TOKEN 环境变量（需要 issues: write 权限）。", file=sys.stderr)
        return 2

    if args.apply:
        ensure_labels(repo, args.token)

    preview: list[str] = []
    created = 0
    for defect in defects:
        title = issue_title(defect)
        body = render(template, defect)
        preview.append(f"## {title}\n\n{body}\n")

        if not args.apply:
            print(f"[演练] 将创建：{title}")
            continue

        nums = existing_issue_numbers(repo, args.token, defect["id"])
        if nums:
            print(f"[跳过] {defect['id']} 已有 issue #{nums[0]}")
            continue
        status, data = api(
            "POST",
            f"{API}/repos/{repo}/issues",
            args.token,
            {"title": title, "body": body, "labels": [label["name"] for label in LABELS]},
        )
        if status == 201:
            created += 1
            print(f"[创建] {defect['id']} → #{data.get('number')} {data.get('html_url')}")
        else:
            print(f"[失败] {defect['id']}：{status} {data.get('error', '')}", file=sys.stderr)

    target = Path(args.preview)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("\n".join(preview), encoding="utf-8", newline="\n")
    if args.apply:
        print(f"完成：新建 {created} 个 issue，跳过 {len(defects) - created} 个。")
    else:
        print(f"演练完成（共 {len(defects)} 条），预览已写入 {target}")
        print("确认无误后加 --apply 真正建单。")
    return 0


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
