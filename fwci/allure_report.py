"""Allure 报告的生成与品牌化。

设计约束（来自需求）：
* 报告的一切可调项都在 `config/allure.yml` 里 —— 这个名字、语言、公司图标、主色；
* 默认中文；
* 换公司图标只替换 `assets/logo.svg`，不改一行 Python。

实现方式：先调 `allure generate --lang zh --name <报告名>` 生成原生报告，
再往 `index.html` 的 `<head>` 末尾注入一小段 CSS/JS：
* 用内联 SVG data URI 覆盖侧边栏的 `.side-nav__brand-icon`；
* 设置浏览器标题、品牌文字、主色、favicon；
* 需要时删掉 Allure 自带的 Google Analytics 脚本（内网环境不该外联）。
"""

from __future__ import annotations

import base64
import json
import os
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

from .config import Settings

BRAND_START = "<!-- fwci-branding:start -->"
BRAND_END = "<!-- fwci-branding:end -->"


@dataclass
class ReportResult:
    """一次报告生成的结果。"""

    ok: bool
    output_dir: Path
    message: str
    detail: str = ""


def _resolve(settings: Settings, value: str) -> Path:
    path = Path(value)
    return path if path.is_absolute() else settings.root / path


def results_dir(settings: Settings) -> Path:
    return _resolve(settings, str(settings.report_cfg.get("results_dir", "build/allure-results")))


def output_dir(settings: Settings) -> Path:
    return _resolve(settings, str(settings.report_cfg.get("output_dir", "build/allure-report")))


def history_dir(settings: Settings) -> Path:
    return _resolve(settings, str(settings.report_cfg.get("history_dir", "build/allure-history")))


# ---------------------------------------------------------------------------
# 环境探测
# ---------------------------------------------------------------------------


def _which(name: str) -> str | None:
    return shutil.which(name)


def find_allure(settings: Settings, explicit: str | None = None) -> Path | None:
    """按「显式参数 → 配置 → 环境变量 → PATH → 本机常见目录」找 allure 可执行文件。"""
    candidates: list[str] = []
    if explicit:
        candidates.append(explicit)
    cfg = settings.allure.get("allure") or {}
    if cfg.get("cli"):
        candidates.append(str(cfg["cli"]))
    if os.environ.get("ALLURE_CLI"):
        candidates.append(os.environ["ALLURE_CLI"])
    found = _which("allure")
    if found:
        candidates.append(found)
    candidates.extend(
        [
            r"D:\tools\allure-2.46.2\bin\allure.bat",
            str(Path.home() / "allure" / "bin" / "allure"),
            "/usr/local/bin/allure",
            "/opt/allure/bin/allure",
        ]
    )
    for item in candidates:
        path = _resolve(settings, item) if not Path(item).is_absolute() else Path(item)
        if path.is_file():
            return path
    return None


def find_java_home(settings: Settings) -> Path | None:
    """返回可用的 JRE/JDK 目录；None 表示 PATH 里的 java 已经够用。"""
    if _which("java"):
        return None
    cfg = settings.allure.get("allure") or {}
    candidates: list[str] = []
    for key in ("java_home",):
        if cfg.get(key):
            candidates.append(str(cfg[key]))
    if os.environ.get("JAVA_HOME"):
        candidates.append(os.environ["JAVA_HOME"])
    candidates.extend([r"D:\tools\jre-17", r"D:\tools\jdk-17", "/usr/lib/jvm/default-java"])
    for item in candidates:
        path = Path(item)
        java = path / "bin" / ("java.exe" if os.name == "nt" else "java")
        if java.is_file():
            return path
    return None


def _env_with_java(settings: Settings) -> dict[str, str]:
    env = dict(os.environ)
    java_home = find_java_home(settings)
    if java_home is not None:
        env["JAVA_HOME"] = str(java_home)
        env["PATH"] = str(java_home / "bin") + os.pathsep + env.get("PATH", "")
    return env


# ---------------------------------------------------------------------------
# 辅助产物：categories / environment / history
# ---------------------------------------------------------------------------


def write_categories(settings: Settings) -> Path | None:
    """把配置里的中文失败分类写成 Allure 的 categories.json。"""
    categories = settings.categories
    if not categories:
        return None
    target = results_dir(settings) / "categories.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    payload = []
    for item in categories:
        entry = {"name": item.get("name", "")}
        if item.get("matchedStatuses"):
            entry["matchedStatuses"] = item["matchedStatuses"]
        for key in ("messageRegex", "traceRegex"):
            if item.get(key):
                entry[key] = item[key]
        payload.append(entry)
    target.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")
    return target


def write_environment(results: Path, values: dict[str, str]) -> Path:
    """写 `environment.properties`。

    Allure 后端用 Java 的 Properties 读取它，默认按 ISO-8859-1 解码，
    所以中文必须转成 `\\uXXXX`，否则报告里显示成问号。
    """
    lines = [
        f"{key}={value}".encode("ascii", "backslashreplace").decode("ascii")
        for key, value in values.items()
    ]
    results.mkdir(parents=True, exist_ok=True)
    target = results / "environment.properties"
    target.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    return target


def seed_history(settings: Settings) -> bool:
    """把上次的报告历史塞回 results，趋势图才有数据；没有历史就返回 False。"""
    src = history_dir(settings)
    if not src.is_dir():
        return False
    dst = results_dir(settings) / "history"
    if dst.exists():
        shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(src, dst)
    return True


def save_history(settings: Settings) -> bool:
    """把本次报告的 history 存下来，供下次使用（CI 里配合 cache/artifact）。"""
    src = output_dir(settings) / "history"
    if not src.is_dir():
        return False
    dst = history_dir(settings)
    if dst.exists():
        shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(src, dst)
    return True


# ---------------------------------------------------------------------------
# 生成
# ---------------------------------------------------------------------------


def _run(cmd: list[str], env: dict[str, str], cwd: Path) -> tuple[int, str]:
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    return proc.returncode, proc.stdout or ""


def generate(settings: Settings, explicit_allure: str | None = None, clean: bool = True) -> ReportResult:
    """调用 allure 生成原生报告（还没注入品牌样式）。"""
    allure = find_allure(settings, explicit_allure)
    out = output_dir(settings)
    if allure is None:
        return ReportResult(
            ok=False,
            output_dir=out,
            message="没找到 allure 命令。请安装 Allure CLI，或在 config/allure.yml 的 allure.cli 里写绝对路径。",
        )
    results = results_dir(settings)
    if not results.is_dir() or not any(results.glob("*-result.json")):
        return ReportResult(
            ok=False,
            output_dir=out,
            message=f"没有可用的测试结果：{results} 下没有 *-result.json，先跑 pytest。",
        )

    seed_history(settings)
    write_categories(settings)

    lang = str(settings.report_cfg.get("language", "zh"))
    name = str(settings.report_cfg.get("name", "测试报告"))
    cmd = [
        str(allure),
        "generate",
        str(results),
        "-o",
        str(out),
        "--lang",
        lang,
        "--name",
        name,
    ]
    if clean:
        cmd.append("--clean")

    code, output = _run(cmd, _env_with_java(settings), settings.root)
    if code != 0:
        return ReportResult(
            ok=False,
            output_dir=out,
            message=f"allure generate 失败（退出码 {code}）：{allure}",
            detail=output[-4000:],
        )
    if not (out / "index.html").is_file():
        return ReportResult(ok=False, output_dir=out, message="allure 报告没有生成 index.html", detail=output[-2000:])
    return ReportResult(ok=True, output_dir=out, message=f"报告已生成：{out}", detail=output[-2000:])


# ---------------------------------------------------------------------------
# 品牌化：图标 / 标题 / 主色
# ---------------------------------------------------------------------------


def _data_uri(logo: Path) -> str:
    suffix = logo.suffix.lower()
    mime = {
        ".svg": "image/svg+xml",
        ".png": "image/png",
        ".ico": "image/x-icon",
        ".jpg": "image/jpeg",
        ".jpeg": "image/jpeg",
        ".webp": "image/webp",
    }.get(suffix, "image/png")
    return f"data:{mime};base64,{base64.b64encode(logo.read_bytes()).decode('ascii')}"


def _brand_snippet(settings: Settings) -> str:
    cfg = settings.report_cfg
    name = str(cfg.get("name", "测试报告"))
    brand = str(cfg.get("brand_text") or name)
    accent = str(cfg.get("accent", "#22D3EE"))
    logo_size = str(cfg.get("logo_size", "26px"))

    logo_path = _resolve(settings, str(cfg.get("logo", "assets/logo.svg")))
    if logo_path.is_file():
        logo_css = (
            ".side-nav__brand-icon{"
            f"background-image:url({_data_uri(logo_path)})!important;"
            "background-size:contain!important;"
            "background-position:center!important;"
            "background-repeat:no-repeat!important;"
            f"width:{logo_size}!important;height:{logo_size}!important;"
            f"inline-size:{logo_size}!important;block-size:{logo_size}!important;"
            "}"
        )
        favicon = _data_uri(logo_path)
    else:
        logo_css = "/* 未找到 logo 文件，保持 Allure 默认图标 */"
        favicon = ""

    title_json = json.dumps(name, ensure_ascii=False)
    brand_json = json.dumps(brand, ensure_ascii=False)
    accent_json = json.dumps(accent, ensure_ascii=False)

    return f"""{BRAND_START}
<style id="fwci-branding-style">
:root{{--fwci-accent:{accent};}}
{logo_css}
.side-nav__brand-text{{font-weight:600;}}
.side-nav .side-nav__brand{{border-bottom:2px solid {accent};}}
a:hover,.widget__link:hover{{color:{accent}!important;}}
.app__header{{border-bottom:2px solid {accent};}}
</style>
<meta name="theme-color" content="{accent}">
<script id="fwci-branding-script">
(function () {{
  var title = {title_json};
  var brand = {brand_json};
  document.title = title;
  var node = document.querySelector('.side-nav__brand-text');
  if (node) {{ node.textContent = brand; }}
  var link = document.querySelector('link[rel="shortcut icon"]') || document.querySelector('link[rel="icon"]');
  if (!link) {{
    link = document.createElement('link');
    link.rel = 'icon';
    document.head.appendChild(link);
  }}
  link.href = {json.dumps(favicon) if favicon else "''"};
}})();
</script>
{BRAND_END}
"""


_ANALYTICS_RE = re.compile(
    r"<script[^>]*src=[\"'][^\"']*(?:google-analytics|googletagmanager)[^\"']*[\"'][^>]*>\s*</script>",
    re.IGNORECASE,
)


def brand(settings: Settings, explicit_allure: str | None = None) -> ReportResult:
    """在已生成的报告上注入品牌样式（幂等：重复执行不会叠加）。"""
    out = output_dir(settings)
    index = out / "index.html"
    if not index.is_file():
        return ReportResult(ok=False, output_dir=out, message=f"报告不存在：{index}")

    html = index.read_text(encoding="utf-8", errors="replace")
    if BRAND_START in html:
        html = re.sub(re.escape(BRAND_START) + r".*?" + re.escape(BRAND_END), "", html, flags=re.S)
    if settings.report_cfg.get("remove_analytics", True):
        html, removed = _ANALYTICS_RE.subn("", html)
        if removed:
            pass

    snippet = _brand_snippet(settings)
    head_end = html.lower().find("</head>")
    if head_end < 0:
        return ReportResult(ok=False, output_dir=out, message="index.html 结构异常：找不到 </head>")
    html = html[:head_end] + snippet + html[head_end:]
    index.write_text(html, encoding="utf-8", newline="\n")
    return ReportResult(ok=True, output_dir=out, message=f"品牌样式已注入：{index}")


def build(
    settings: Settings,
    explicit_allure: str | None = None,
    clean: bool = True,
    skip_brand: bool = False,
) -> ReportResult:
    """完整流程：生成 + 品牌化 + 保存历史。"""
    result = generate(settings, explicit_allure=explicit_allure, clean=clean)
    if not result.ok:
        return result
    if not skip_brand:
        branded = brand(settings, explicit_allure=explicit_allure)
        if not branded.ok:
            return branded
    save_history(settings)
    return result


def describe(settings: Settings) -> dict[str, str]:
    """给 CLI 打印用的环境摘要。"""
    allure = find_allure(settings)
    java_home = find_java_home(settings)
    return {
        "报告名": str(settings.report_cfg.get("name", "")),
        "语言": str(settings.report_cfg.get("language", "zh")),
        "图标": str(_resolve(settings, str(settings.report_cfg.get("logo", "assets/logo.svg")))),
        "allure": str(allure) if allure else "（未找到）",
        "java": str(java_home) if java_home else "（用 PATH 里的 java）",
        "结果目录": str(results_dir(settings)),
        "输出目录": str(output_dir(settings)),
    }


def main(argv: list[str] | None = None) -> int:
    """`python -m fwci.report build` 的入口。"""
    from .config import load_settings

    args = list(sys.argv[1:] if argv is None else argv)
    command = args[0] if args else "build"
    settings = load_settings()
    if command == "build":
        result = build(settings)
        print(result.message)
        if result.detail and not result.ok:
            print(result.detail, file=sys.stderr)
        return 0 if result.ok else 1
    if command == "info":
        for key, value in describe(settings).items():
            print(f"{key}: {value}")
        return 0
    print(f"未知子命令：{command}（支持 build / info）", file=sys.stderr)
    return 2


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
