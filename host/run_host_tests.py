#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
主机 C 单元测试 runner（Windows / Ubuntu 通用，无网络、无 make 依赖）

做什么
------
1. 自动发现 host/cases/*.c（一个 .c = 一个可执行文件）；
2. 按 cases 清单挑选对应的真实固件源码 + 桩头文件目录 + mock 实现，
   用 gcc -std=c99 编译到 build/ 下；
3. 运行可执行文件，收集 stdout 上的 JSON Lines；
4. 汇总成 JSON 数组写入结果文件，并在控制台打印 pass/fail 统计与耗时。

用法
----
    python host/run_host_tests.py \
        --boot-dir D:\\workspace\\boot\\WorkforTianMuXinWang \
        --app-dir  D:\\workspace\\app\\WorkforTianMuXinWang

    # 覆盖编译器 / 输出目录 / 结果文件
    python host/run_host_tests.py ... --gcc /usr/bin/gcc --out build --json out.json

退出码
------
    0 = 全部通过
    1 = 有用例失败（含编译失败）
    2 = 环境错误（找不到 gcc / 目录不存在 / 没有 case 文件）
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
STUBS_DIR = os.path.join(HERE, "stubs")
MOCKS_DIR = os.path.join(HERE, "mocks")
CASES_DIR = os.path.join(HERE, "cases")

COMPILE_TIMEOUT = 180
RUN_TIMEOUT = 120

# ---------------------------------------------------------------------------
# 每个 case 文件需要哪些真实源码 / 头文件目录 / mock
#
#   "sources": [(仓库, 相对路径), ...]   仓库 = "boot" | "app"
#   "includes": [(仓库, 相对路径), ...]
#   "mocks": ["mock_xxx.c", ...]（文件名，位于 host/mocks/）
#
# 新增 case 时：把条目加到这里即可（未登记的文件走 DEFAULT_CASE，
# 只把四个固件目录加进 -I、不编译固件源码、链接全部 mock）。
# ---------------------------------------------------------------------------
CASES = {
    "test_crc32.c": {
        "sources": [("boot", "24CXX/cdb_crc_32.c")],
        "includes": [("boot", "24CXX")],
        "mocks": [],
    },
    "test_life_cnt.c": {
        "sources": [("boot", "LOG/life_cnt.c")],
        "includes": [("boot", "LOG"), ("boot", "24CXX")],
        "mocks": ["mock_flash.c"],
    },
    "test_log_base.c": {
        "sources": [("app", "LOG/log_base.c")],
        "includes": [("app", "LOG"), ("app", "24CXX")],
        "mocks": ["mock_eeprom.c"],
    },
}

DEFAULT_CASE = {
    "sources": [],
    "includes": [("boot", "24CXX"), ("boot", "LOG"), ("app", "LOG"), ("app", "24CXX")],
    "mocks": ["mock_flash.c", "mock_eeprom.c"],
}

CASE_RE = re.compile(r"\bTEST_CASE\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
MODULE_RE = re.compile(r'#\s*define\s+TF_MODULE\s+"([^"]*)"')


def log(msg):
    print(msg, flush=True)


def which_gcc(explicit):
    """返回可用的 gcc 路径；找不到返回 None。"""
    candidates = []
    if explicit:
        candidates.append(explicit)
    if os.name == "nt":
        # 本机装好的 MSYS2（推荐，gcc 16.x）→ Qt 自带 MinGW（老，4.7.2，仅兜底）
        candidates.append(r"D:\Tools\msys64\mingw64\bin\gcc.exe")
        candidates.append(r"C:\msys64\mingw64\bin\gcc.exe")
        candidates.append(r"D:\down\qt\Tools\MinGW\bin\gcc.exe")
    candidates.extend(["gcc", "cc"])

    for cand in candidates:
        if os.path.isabs(cand) or os.sep in cand:
            if os.path.isfile(cand):
                return cand
        else:
            found = shutil.which(cand)
            if found:
                return found
    return None


def resolve_gcc(explicit):
    """
    解析编译器路径。
    - 显式给了 --gcc：只认这一个，找不到就明确报错（不偷偷回退到别的 gcc，
      否则 CI 上"指定了却用错编译器"极难发现）；
    - 没给：Windows 先试 MinGW 默认路径，再试 PATH；Linux 试 PATH 里的 gcc/cc。
    """
    if explicit:
        if os.path.isabs(explicit) or os.sep in explicit:
            return explicit if os.path.isfile(explicit) else None
        found = shutil.which(explicit)
        return found
    return which_gcc(None)


def gcc_version(gcc):
    try:
        proc = subprocess.run([gcc, "--version"], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=30)
        first = proc.stdout.decode("utf-8", "replace").splitlines()
        return first[0] if first else "(unknown)"
    except Exception as exc:  # noqa: BLE001 - 版本探测失败不应中断
        return "(version probe failed: %s)" % exc


def _ascii_dir(*parts):
    """返回一个纯 ASCII 的临时目录路径；都不安全时返回空串。"""
    cands = [os.path.join(*parts)]
    if os.name == "nt":
        cands.append(os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "Temp"))
    else:
        cands.extend(["/tmp", "/var/tmp"])
    for cand in cands:
        if cand and all(ord(ch) < 128 for ch in cand):
            return cand
    return ""


def build_env(gcc, out_dir):
    """
    为编译器准备子进程环境。两个真机上踩过的坑：

    1) MSYS2 的 cc1.exe / as.exe 依赖 mingw64/bin 下的 DLL。该目录不在 PATH 时，
       gcc 会**静默失败**：退出码 1、一行输出都没有，极难定位。
       → 把编译器所在目录前置到子进程 PATH。
    2) 用户名含中文时 %TEMP% 形如 C:\\Users\\大古\\...，MinGW 的汇编器按 ANSI 代码页
       解释该路径，报 "can't create ...ccXXXX.o: No such file or directory"。
       → 把 TMP/TEMP/TMPDIR 指到纯 ASCII 的构建目录。
    """
    env = dict(os.environ)
    gcc_dir = os.path.dirname(os.path.abspath(gcc)) if os.path.dirname(gcc) else ""
    if gcc_dir and os.path.isdir(gcc_dir):
        env["PATH"] = gcc_dir + os.pathsep + env.get("PATH", "")
    tmp = _ascii_dir(out_dir, "tmp")
    if tmp:
        os.makedirs(tmp, exist_ok=True)
        for key in ("TMP", "TEMP", "TMPDIR"):
            env[key] = tmp
    return env


def probe_compiler(gcc, env, out_dir):
    """
    真跑一次最小编译，返回 (ok, detail)。

    为什么值得多花 0.2 秒："编译器不存在" 和 "编译器存在但编不出来" 是两类故障，
    不探测的话后者会伪装成 35 条用例全部 COMPILE FAILED，白排半小时。
    """
    src = os.path.join(out_dir, "_probe.c")
    exe = os.path.join(out_dir, "_probe.exe" if os.name == "nt" else "_probe")
    try:
        os.makedirs(out_dir, exist_ok=True)
        with open(src, "w", encoding="ascii") as fh:
            fh.write("int main(void){return 0;}\n")
        proc = subprocess.run([gcc, "-std=c99", "-o", exe, src],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              env=env, timeout=60)
        detail = proc.stdout.decode("utf-8", "replace").strip()
        if proc.returncode == 0 and os.path.isfile(exe):
            return True, ""
        hint = ""
        if not detail:
            hint = ("gcc 一行输出都没有就失败：通常是 PATH 缺编译器目录（cc1/as 找不到 DLL），"
                    "或 TMP 指向含中文的路径")
        return False, " | ".join(x for x in (detail, hint) if x)
    except Exception as exc:  # noqa: BLE001 - 探测失败要报清楚，而不是崩栈
        return False, "probe raised: %s" % exc


def scan_cases(case_path):
    """从源文件里扫出模块名与 case 名（顺序即源码顺序）。"""
    with open(case_path, "r", encoding="utf-8", errors="replace") as fh:
        text = fh.read()
    mod_match = MODULE_RE.search(text)
    module = mod_match.group(1) if mod_match else "case"
    names = CASE_RE.findall(text)
    return module, names


def result(case_id, status, message="", file="", line=0, case_file="",
           file_elapsed_ms=0):
    return {
        "case": case_id,
        "status": status,
        "message": message,
        "file": file,
        "line": line,
        "case_file": case_file,
        "file_elapsed_ms": file_elapsed_ms,
    }


def compiler_failure(case_arg, module, names, log_text, elapsed_ms):
    """编译失败：该文件所有 case 记为 fail，附编译器日志尾部。"""
    tail = "\n".join(log_text.strip().splitlines()[-40:])
    msg = "compilation failed; last 40 lines of compiler log:\n" + tail
    return [result(module + "::" + n, "fail", msg, case_arg, 0,
                   os.path.basename(case_arg), elapsed_ms) for n in names]


def stage_source(repo, path, staged_root):
    """
    把固件源文件原样复制到 build/staged/<repo>/ 下再编译。

    为什么必须复制：C 的 #include "xxx.h" 先查"包含者所在目录"，再查 -I。
    life_cnt.c 所在目录就是固件 LOG/ 目录，里面有真的 life_cnt.h
    （LIFE_CNT_FLASH_ADDR = 0x08005640 绝对地址），-I stubs 根本轮不到，
    于是主机上会去读 0x08005640 直接段错误。
    复制到 staged 目录后，该目录只有 .c 没有同名头文件，quoted include
    才会落到 -I host/stubs，桩头文件生效。源码字节不变，仍是真实源码。
    """
    dest_dir = os.path.join(staged_root, repo)
    os.makedirs(dest_dir, exist_ok=True)
    dest = os.path.join(dest_dir, os.path.basename(path))
    shutil.copyfile(path, dest)
    return dest


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="编译并运行主机 C 单元测试（真实固件源码 + 桩 + mock）")
    parser.add_argument("--boot-dir", required=True, help="Boot 仓库根目录")
    parser.add_argument("--app-dir", required=True, help="App 仓库根目录")
    parser.add_argument("--gcc", default=None, help="gcc 可执行文件路径（默认自动探测）")
    parser.add_argument("--out", default=None, help="构建目录（默认 host/build）")
    parser.add_argument("--json", default=None,
                        help="汇总结果 JSON 文件（默认 <out>/results.json）")
    args = parser.parse_args(argv)

    out_dir = os.path.abspath(args.out) if args.out else os.path.join(HERE, "build")
    json_path = (os.path.abspath(args.json) if args.json
                 else os.path.join(out_dir, "results.json"))

    gcc = resolve_gcc(args.gcc)
    if gcc is None:
        if args.gcc:
            log("ERROR: --gcc 指定的编译器不存在或不可执行: %s" % args.gcc)
        else:
            log("ERROR: 找不到 gcc。可用 --gcc 指定，例如：")
            log(r"  --gcc D:\down\qt\Tools\MinGW\bin\gcc.exe")
            log("  --gcc /usr/bin/gcc")
        return 2

    if not os.path.isdir(args.boot_dir):
        log("ERROR: --boot-dir 不存在: %s" % args.boot_dir)
        return 2
    if not os.path.isdir(args.app_dir):
        log("ERROR: --app-dir 不存在: %s" % args.app_dir)
        return 2
    if not os.path.isdir(CASES_DIR):
        log("ERROR: 找不到 cases 目录: %s" % CASES_DIR)
        return 2

    case_files = sorted(f for f in os.listdir(CASES_DIR) if f.endswith(".c"))
    if not case_files:
        log("ERROR: %s 下没有 *.c 用例文件" % CASES_DIR)
        return 2

    os.makedirs(out_dir, exist_ok=True)
    repos = {"boot": os.path.abspath(args.boot_dir),
             "app": os.path.abspath(args.app_dir)}

    env = build_env(gcc, out_dir)
    probe_ok, probe_detail = probe_compiler(gcc, env, out_dir)
    if not probe_ok:
        log("ERROR: 编译器存在，但连最小编译都过不了: %s" % gcc)
        log("       %s" % probe_detail)
        log("       排查顺序：")
        log("         1. PATH 是否包含 %s" % (os.path.dirname(gcc) or gcc))
        log("         2. TMP/TEMP 是否含非 ASCII 字符（中文用户名会触发）")
        return 2

    log("gcc      : %s" % gcc)
    log("version  : %s" % gcc_version(gcc))
    log("tmp      : %s" % env.get("TMP", "(inherited)"))
    log("boot-dir : %s" % repos["boot"])
    log("app-dir  : %s" % repos["app"])
    log("out      : %s" % out_dir)
    log("json     : %s" % json_path)
    log("")

    all_results = []
    total_start = time.perf_counter()
    file_stats = []
    staged_root = os.path.join(out_dir, "staged")

    for idx, name in enumerate(case_files, start=1):
        case_path = os.path.join(CASES_DIR, name)
        module, names = scan_cases(case_path)
        cfg = CASES.get(name, DEFAULT_CASE)

        # 传给 gcc 的用例路径尽量相对，这样 JSON 里的 file 字段短一些
        try:
            rel = os.path.relpath(case_path, os.getcwd())
            case_arg = case_path if rel.startswith("..") else rel
        except ValueError:
            case_arg = case_path

        exe_path = os.path.join(out_dir, os.path.splitext(name)[0] +
                                (".exe" if os.name == "nt" else ""))

        includes = [STUBS_DIR, HERE, MOCKS_DIR]
        sources = []
        missing = []
        for repo, sub in cfg["includes"]:
            path = os.path.join(repos[repo], sub)
            if os.path.isdir(path):
                includes.append(path)
            else:
                missing.append(path)
        for repo, sub in cfg["sources"]:
            path = os.path.join(repos[repo], sub)
            if os.path.isfile(path):
                sources.append(stage_source(repo, path, staged_root))
            else:
                missing.append(path)

        started = time.perf_counter()
        if missing:
            msg = "missing input(s): " + ", ".join(missing)
            log("[%d/%d] %s  SKIP: %s" % (idx, len(case_files), name, msg))
            all_results.extend(result(module + "::" + n, "fail", msg, case_arg, 0,
                                      name, 0) for n in names)
            file_stats.append((name, 0, len(names), time.perf_counter() - started))
            continue

        mocks = [os.path.join(MOCKS_DIR, m) for m in cfg["mocks"]]
        cmd = [gcc, "-std=c99", "-O1", "-Wall", "-Wextra"]
        for inc in includes:
            cmd.extend(["-I", inc])
        cmd.append(case_arg)
        cmd.extend(sources)
        cmd.extend(mocks)
        cmd.extend(["-o", exe_path])

        try:
            proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  env=env, timeout=COMPILE_TIMEOUT)
            compile_out = proc.stdout.decode("utf-8", "replace")
            compile_rc = proc.returncode
        except subprocess.TimeoutExpired:
            compile_out = "gcc compile timed out after %ds" % COMPILE_TIMEOUT
            compile_rc = -1

        if compile_rc != 0 or not os.path.isfile(exe_path):
            elapsed = time.perf_counter() - started
            log("[%d/%d] %s  COMPILE FAILED (%.2fs)" % (idx, len(case_files), name, elapsed))
            log(compile_out.rstrip())
            all_results.extend(compiler_failure(case_arg, module, names, compile_out,
                                                int(elapsed * 1000)))
            file_stats.append((name, 0, len(names), elapsed))
            continue

        # ---- 运行 ----
        run_out = ""
        run_err = ""
        run_rc = 0
        try:
            run_proc = subprocess.run([exe_path], stdout=subprocess.PIPE,
                                      stderr=subprocess.PIPE, env=env,
                                      timeout=RUN_TIMEOUT)
            run_out = run_proc.stdout.decode("utf-8", "replace")
            run_err = run_proc.stderr.decode("utf-8", "replace")
            run_rc = run_proc.returncode
        except subprocess.TimeoutExpired:
            run_err = "test binary timed out after %ds" % RUN_TIMEOUT
            run_rc = -1

        entries = []
        for line in run_out.splitlines():
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                entries.append(json.loads(line))
            except ValueError:
                # 非 JSON 行（例如被测源码里的 printf）忽略
                continue

        by_case = {}
        for entry in entries:
            cid = entry.get("case", "")
            by_case.setdefault(cid, []).append(entry)

        elapsed = time.perf_counter() - started
        passed = 0
        failed = 0
        for case_name in names:
            cid = module + "::" + case_name
            group = by_case.get(cid)
            if not group:
                msg = "case produced no JSON output"
                if run_rc != 0:
                    msg += " (process exit code %d)" % run_rc
                if run_err.strip():
                    msg += "; stderr: " + run_err.strip().splitlines()[-1]
                all_results.append(result(cid, "fail", msg, case_arg, 0, name,
                                          int(elapsed * 1000)))
                failed += 1
                continue
            case_failed = [e for e in group if e.get("status") != "pass"]
            if case_failed:
                # 同一 case 可能有多个 CHECK 失败（框架不 abort），
                # 汇总成一条记录，保证 JSON 数组里 case id 唯一，
                # 每条失败的文件:行号写进 message，便于定位。
                parts = []
                for e in case_failed:
                    parts.append("%s:%s: %s" % (e.get("file", ""), e.get("line", 0),
                                                e.get("message", "")))
                all_results.append(result(cid, "fail", " | ".join(parts),
                                          case_failed[0].get("file", ""),
                                          case_failed[0].get("line", 0),
                                          name, int(elapsed * 1000)))
                failed += 1
            else:
                all_results.append(result(cid, "pass", "", case_arg, 0, name,
                                          int(elapsed * 1000)))
                passed += 1

        file_stats.append((name, passed, failed, elapsed))
        log("[%d/%d] %s  %d passed, %d failed  (%.2fs)" %
            (idx, len(case_files), name, passed, failed, elapsed))

    total_elapsed = time.perf_counter() - total_start

    # ---- 汇总 ----
    total_pass = sum(1 for r in all_results if r["status"] == "pass")
    total_fail = sum(1 for r in all_results if r["status"] != "pass")

    log("")
    log("=" * 68)
    for name, passed, failed, elapsed in file_stats:
        log("  %-22s %3d passed  %3d failed   %6.2fs" % (name, passed, failed, elapsed))
    log("-" * 68)
    log("  files: %d   cases: %d   passed: %d   failed: %d   total: %.2fs" %
        (len(case_files), total_pass + total_fail, total_pass, total_fail,
         total_elapsed))

    if total_fail:
        log("")
        log("失败明细：")
        for item in all_results:
            if item["status"] != "pass":
                log("  FAIL %s  %s:%s" % (item["case"], item["file"], item["line"]))
                for msg_line in str(item["message"]).splitlines():
                    log("       " + msg_line)

    os.makedirs(os.path.dirname(json_path) or ".", exist_ok=True)
    with open(json_path, "w", encoding="utf-8") as fh:
        json.dump(all_results, fh, ensure_ascii=False, indent=2)
        fh.write("\n")
    log("")
    log("JSON: %s" % json_path)

    return 0 if total_fail == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
