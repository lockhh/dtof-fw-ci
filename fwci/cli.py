"""命令行入口：`fwci gate` 是 CI 里真正跑的那一条命令。

顺序固定：静态检查 → 不通过就停 → 通过才跑 pytest → 生成 Allure 报告。
"""

from __future__ import annotations

import argparse
import shlex
import json
import os
import subprocess
import sys
from pathlib import Path

from . import allure_report
from .config import ConfigError, Settings, load_settings
from .firmware import Firmware
from .gate import run_static_gate, write_summary
from .rules import summarize

def _utf8_console() -> None:
    """Windows 的英文 runner 默认代码页是 cp1252，直接打印中文会抛 UnicodeEncodeError。"""
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass

EXIT_OK = 0
EXIT_GATE_FAILED = 1
EXIT_ENV_ERROR = 2


def _load(args: argparse.Namespace) -> Settings:
    if getattr(args, "boot_dir", None) and getattr(args, "app_dir", None):
        os.environ["FW_BOOT_DIR"] = str(Path(args.boot_dir).resolve())
        os.environ["FW_APP_DIR"] = str(Path(args.app_dir).resolve())
    elif getattr(args, "boot_dir", None) or getattr(args, "app_dir", None):
        raise ConfigError("--boot-dir 与 --app-dir 必须同时给出")
    return load_settings()


def _firmware(settings: Settings) -> Firmware:
    fw = Firmware(
        settings.paths,
        settings.static_cfg.get("include"),
        settings.static_cfg.get("exclude"),
    )
    if not fw.files:
        raise ConfigError(
            "没有扫描到 C 文件。确认 fixtures/snapshot/ 存在，"
            "或用 --boot-dir/--app-dir 指向真实固件仓库。\n"
            f"当前查找位置：{settings.paths.describe()}"
        )
    return fw


def _banner(text: str) -> None:
    print(f"\n=== {text} " + "=" * max(0, 72 - len(text)))


def cmd_static(args: argparse.Namespace) -> int:
    settings = _load(args)
    firmware = _firmware(settings)
    gate = run_static_gate(settings, firmware)
    _banner("静态检查")
    print(gate.table())
    print()
    print(gate.headline())
    if gate.cppcheck:
        print(f"cppcheck：{gate.cppcheck.detail.splitlines()[0] if gate.cppcheck.detail else '已跳过'}")
    for reason in gate.reasons:
        print(f"  ✗ {reason}")
    write_summary(settings.root / "build" / "gate-static.json", gate)
    return EXIT_OK if gate.ok else EXIT_GATE_FAILED


def _extra_pytest_args(args: argparse.Namespace) -> list[str]:
    """拼出要透传给 pytest 的额外参数。

    两种写法都支持：
      fwci gate --pytest-args "-m 'not host'"
      fwci gate -- -m "not host"
    """
    extra = list(getattr(args, "pytest_args", None) or [])
    while extra and extra[0] == "--":
        extra.pop(0)
    raw = getattr(args, "pytest_args_string", None)
    if raw:
        extra = shlex.split(raw) + extra
    return extra


def _run_pytest(settings: Settings, extra: list[str]) -> int:
    results = allure_report.results_dir(settings)
    results.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable,
        "-m",
        "pytest",
        "-p",
        "no:cacheprovider",
        "--clean-alluredir",
        "--alluredir",
        str(results),
        *extra,
    ]
    env = dict(os.environ)
    env["FW_BOOT_DIR"] = str(settings.paths.boot)
    env["FW_APP_DIR"] = str(settings.paths.app)
    print("\n$ " + " ".join(cmd))
    proc = subprocess.run(cmd, cwd=str(settings.root), env=env)
    return proc.returncode


def cmd_test(args: argparse.Namespace) -> int:
    settings = _load(args)
    return _run_pytest(settings, _extra_pytest_args(args))


def cmd_report(args: argparse.Namespace) -> int:
    settings = _load(args)
    if args.lang:
        settings.report_cfg["language"] = args.lang  # type: ignore[index]
    result = allure_report.build(settings, explicit_allure=args.allure, clean=not args.keep)
    print(result.message)
    if not result.ok and result.detail:
        print(result.detail, file=sys.stderr)
    return EXIT_OK if result.ok else EXIT_GATE_FAILED


def cmd_gate(args: argparse.Namespace) -> int:
    settings = _load(args)
    firmware = _firmware(settings)

    _banner("第 1 步 / 3：静态检查（不通过就不跑测试）")
    gate = run_static_gate(settings, firmware)
    print(gate.table())
    print()
    print(gate.headline())
    write_summary(settings.root / "build" / "gate-static.json", gate)
    if not gate.ok:
        for reason in gate.reasons:
            print(f"  ✗ {reason}")
        print("\n静态检查未通过，已阻止执行测试用例。")
        return EXIT_GATE_FAILED

    _banner("第 2 步 / 3：测试用例（静态 + 契约 + 主机单元测试）")
    code = _run_pytest(settings, _extra_pytest_args(args))
    if code != 0:
        print(f"\npytest 退出码 {code}：测试未全部通过。")

    if args.no_report:
        return code

    _banner("第 3 步 / 3：生成 Allure 报告")
    if args.lang:
        settings.report_cfg["language"] = args.lang  # type: ignore[index]
    result = allure_report.build(settings, explicit_allure=args.allure, clean=True)
    print(result.message)
    if not result.ok:
        print(result.detail, file=sys.stderr)
        return EXIT_GATE_FAILED
    return code


def _add_common(parser: argparse.ArgumentParser, suppress_defaults: bool = False) -> None:
    """把通用参数同时挂到主命令和子命令上。

    子命令那一份用 SUPPRESS 作默认值，否则子解析器的 None 会覆盖
    写在子命令前面的参数（argparse 的经典坑）。
    """
    default = argparse.SUPPRESS if suppress_defaults else None
    parser.add_argument("--boot-dir", default=default,
                        help="Boot 固件仓库目录（默认用 fixtures/snapshot）")
    parser.add_argument("--app-dir", default=default,
                        help="App 固件仓库目录（默认用 fixtures/snapshot）")
    parser.add_argument("--allure", default=default,
                        help="allure 可执行文件路径（默认自动探测）")
    parser.add_argument("--lang", default=default,
                        help="覆盖报告语言（默认取 config/allure.yml）")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="fwci",
        description="TM-SA100 固件质量门禁：静态检查 → 测试用例 → Allure 中文报告",
    )
    _add_common(parser)

    sub = parser.add_subparsers(dest="command")

    gate = sub.add_parser("gate", help="完整门禁：静态 → 测试 → 报告")
    _add_common(gate, suppress_defaults=True)
    gate.add_argument("--no-report", action="store_true", help="只跑到测试，不生成报告")
    gate.add_argument("--pytest-args", dest="pytest_args_string", metavar="ARGS",
                      help="透传给 pytest 的参数（字符串），如 --pytest-args \"-m 'not host'\"")
    gate.add_argument("pytest_args", nargs=argparse.REMAINDER,
                      help="透传给 pytest 的参数，写在 -- 之后，如 -- -m \"not host\"")
    gate.set_defaults(func=cmd_gate)

    static = sub.add_parser("static", help="只跑静态检查")
    _add_common(static, suppress_defaults=True)
    static.set_defaults(func=cmd_static)

    test = sub.add_parser("test", help="只跑 pytest（不生成报告）")
    _add_common(test, suppress_defaults=True)
    test.add_argument("--pytest-args", dest="pytest_args_string", metavar="ARGS",
                      help="透传给 pytest 的参数（字符串）")
    test.add_argument("pytest_args", nargs=argparse.REMAINDER,
                      help="透传给 pytest 的参数，写在 -- 之后")
    test.set_defaults(func=cmd_test)

    report = sub.add_parser("report", help="用已有结果生成 Allure 报告")
    _add_common(report, suppress_defaults=True)
    report.add_argument("--keep", action="store_true", help="不清理旧报告目录")
    report.set_defaults(func=cmd_report)

    return parser


def main(argv: list[str] | None = None) -> int:
    _utf8_console()
    parser = build_parser()
    args = parser.parse_args(argv)
    if not getattr(args, "func", None):
        args = parser.parse_args(["gate", *(argv or [])])
    try:
        return int(args.func(args))
    except ConfigError as exc:
        print(f"配置错误：{exc}", file=sys.stderr)
        return EXIT_ENV_ERROR


if __name__ == "__main__":  # pragma: no cover
    raise SystemExit(main())
