"""把需要的固件源码文件快照进 fixtures/snapshot/，让 CI 不依赖私有仓库。

用法（默认从 D:\\workspace 下的实仓读取）：
    python tools/snapshot_fixtures.py
    python tools/snapshot_fixtures.py --boot D:\\path\\boot --app D:\\path\\app
    python tools/snapshot_fixtures.py --git-hash   # 额外打印可写进 SNAPSHOT.json 的提交号

生成：
    fixtures/snapshot/boot/...       与实仓同相对路径
    fixtures/snapshot/app/...
    fixtures/snapshot/SNAPSHOT.json  来源、时间、commit、每个文件的 sha256
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BOOT = Path(r"D:\workspace\boot\WorkforTianMuXinWang")
DEFAULT_APP = Path(r"D:\workspace\app\WorkforTianMuXinWang")

# 只快照测试真正用到的文件，控制仓库体积
FILES: dict[str, list[str]] = {
    "boot": [
        "main.c",
        "24CXX/bootloader.h",
        "24CXX/bootloader.c",
        "24CXX/cdb.h",
        "24CXX/cdb_crc_32.c",
        "24CXX/cdb_data_handle.c",
        "24CXX/i2c.c",
        "24CXX/timer.c",
        "LOG/life_cnt.c",
        "LOG/life_cnt.h",
    ],
    "app": [
        "main.c",
        "24CXX/bootloader.h",
        "24CXX/cdb.h",
        "24CXX/cdb_data_handle.c",
        "24CXX/control.h",
        "24CXX/control.c",
        "24CXX/i2c.c",
        "24CXX/i2c.h",
        "24CXX/gpio_cfg.c",
        "24CXX/ntc.c",
        "LOG/log_base.c",
        "LOG/log_base.h",
        "LOG/log_alarm.c",
        "LOG/log_alarm.h",
        "LOG/log_alarm_inter.h",
        "LOG/log_perf.h",
        "LOG/log_perf_inter.h",
        "LOG/log_op.h",
        "LOG/log_op_inter.h",
        "LOG/log_dead.h",
        "LOG/log_dead.c",
        "LOG/log_dead_inter.h",
        "LOG/life_cnt.c",
        "LOG/life_cnt.h",
        "ALARM/alarm_handle_sum.c",
        "ALARM/alarm_handle_defs.h",
        "ALARM/mcu_power_alarm.c",
        "ADC/adc.c",
        "SG/upgrade/sg_fw_upgrade.h",
        "SG/config/sg_config.h",
    ],
}

ALSO = {
    "version": "版本记录.md",
    "cursor_rule": ".cursor/rules/local-git-backup.mdc",
}


def sha256(path: Path) -> str:
    """按 LF 归一再算摘要。

    Windows 上 core.autocrlf 会把 LF 检出成 CRLF，若直接对字节取摘要，
    同一份源码在不同平台会得到不同的值，快照校验就会假失败。
    """
    return hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def git_head(repo: Path) -> str | None:
    try:
        out = subprocess.run(
            ["git", "-C", str(repo), "rev-parse", "HEAD"],
            capture_output=True, text=True, timeout=20,
        )
    except (OSError, subprocess.TimeoutExpired):
        return None
    return out.stdout.strip() if out.returncode == 0 and out.stdout.strip() else None


def snapshot(project: str, source: Path, target: Path) -> list[dict]:
    entries: list[dict] = []
    for rel in FILES[project]:
        src = source / rel
        if not src.is_file():
            print(f"  [跳过] 不存在：{src}")
            continue
        dst = target / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        entries.append({"path": rel, "bytes": src.stat().st_size, "sha256": sha256(src)})
        print(f"  [复制] {project}/{rel}  {src.stat().st_size:>7} B")
    return entries


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="生成固件源码快照")
    ap.add_argument("--boot", type=Path, default=DEFAULT_BOOT)
    ap.add_argument("--app", type=Path, default=DEFAULT_APP)
    ap.add_argument("--out", type=Path, default=ROOT / "fixtures" / "snapshot")
    ap.add_argument("--git-hash", action="store_true", help="只打印两个仓库的 HEAD")
    args = ap.parse_args(argv)

    if args.git_hash:
        print("boot:", git_head(args.boot))
        print("app:", git_head(args.app))
        return 0

    if not (args.boot / "main.c").is_file():
        print(f"错误：Boot 工程不存在或路径不对：{args.boot}", file=sys.stderr)
        return 2
    if not (args.app / "main.c").is_file():
        print(f"错误：App 工程不存在或路径不对：{args.app}", file=sys.stderr)
        return 2

    args.out.mkdir(parents=True, exist_ok=True)
    print(f"Boot: {args.boot}")
    boot_files = snapshot("boot", args.boot, args.out / "boot")
    print(f"App : {args.app}")
    app_files = snapshot("app", args.app, args.out / "app")

    manifest = {
        "generated_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "boot": {"source": str(args.boot), "commit": git_head(args.boot), "files": boot_files},
        "app": {"source": str(args.app), "commit": git_head(args.app), "files": app_files},
    }
    (args.out / "SNAPSHOT.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    print(f"完成：{len(boot_files)} + {len(app_files)} 个文件 → {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
