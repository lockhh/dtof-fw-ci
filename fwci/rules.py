"""静态检查规则。

设计原则：
    - 每条规则只回答一个「能不能上产线」的问题，报出位置 + 为什么 + 怎么改
    - 规则只看裸代码（注释已被去掉），所以「注释掉的防御」不会误判为存在
    - 严重级别：error 阻断合并，warning 计入趋势，info 只做提示
    - 判定标准（阈值/豁免/已知缺陷）全部在 config/gate.yaml
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Callable, Iterable

from . import flashmap
from .config import Settings
from .firmware import Firmware

SEVERITY_ORDER = {"error": 0, "warning": 1, "info": 2}


@dataclass(frozen=True)
class Finding:
    rule: str
    severity: str
    rel: str
    line: int | None
    message: str
    hint: str = ""

    def as_dict(self) -> dict:
        return {
            "rule": self.rule,
            "severity": self.severity,
            "file": self.rel,
            "line": self.line,
            "message": self.message,
            "hint": self.hint,
        }

    def where(self) -> str:
        return f"{self.rel}:{self.line}" if self.line else self.rel

    def __str__(self) -> str:
        return f"[{self.severity.upper()}] {self.rule} {self.where()} {self.message}"


# ---------------------------------------------------------------------------
# 每条规则：id / 标题 / 级别 / 检查函数
# ---------------------------------------------------------------------------

Rule = Callable[[Firmware, Settings], Iterable[Finding]]


@dataclass(frozen=True)
class RuleSpec:
    id: str
    title: str
    severity: str
    check: Rule


def _line_of_offset(text: str, base_line: int, offset: int) -> int:
    return base_line + text.count("\n", 0, offset)


def _extract_block(text: str, open_pos: int) -> str:
    """从 '{' 位置取出配平的块（含大括号）。"""
    depth = 0
    for k in range(open_pos, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[open_pos:k + 1]
    return text[open_pos:]


# -- R-WDT-001 ---------------------------------------------------------------


def rule_watchdog_never_armed(fw: Firmware, _: Settings) -> Iterable[Finding]:
    """按工程分别判断：有 fwdgt_init 定义没调用 / 有喂狗没初始化，都算没开狗。"""
    out: list[Finding] = []
    projects = sorted(fw.projects)
    for project in projects:
        defs = [fn for fn in fw.functions if fn.name == "fwdgt_init" and fn.rel.startswith(project + "/")]
        calls = [
            (rel, line) for rel, line, _ in fw.find_code(r"\bfwdgt_init\s*\(")
            if rel.startswith(project + "/")
            and not any(rel == fn.rel and fn.start_line <= line <= fn.end_line for fn in defs)
        ]
        reloads = [
            (rel, line) for rel, line, _ in fw.find_code(r"\bfwdgt_counter_reload\s*\(")
            if rel.startswith(project + "/")
            and not any(rel == fn.rel and fn.start_line <= line <= fn.end_line for fn in defs)
        ]
        if calls:
            continue
        if defs:
            fn = defs[0]
            out.append(Finding(
                "watchdog-not-armed", "error", fn.rel, fn.start_line,
                "定义了 fwdgt_init()，但全工程没有任何地方调用它，看门狗不会启动",
                "在主循环之前调一次 fwdgt_init()；否则满地的喂狗调用都是空操作",
            ))
        elif reloads:
            rel, line = reloads[0]
            out.append(Finding(
                "watchdog-not-armed", "error", rel, line,
                "调用 fwdgt_counter_reload() 喂狗，但工程里没有 fwdgt_init()，看门狗从未启动",
                "要么补 fwdgt_init(分频/重装)，要么删掉喂狗调用",
            ))
    return out


# -- R-IRQ-001 ---------------------------------------------------------------


_IRQ_DISABLE = re.compile(
    r"\b(?:i2c|usart|spi|adc|timer|exti)_interrupt_disable\s*\(|\binterrupt_disable\s*\("
)


def rule_interrupt_disable_in_irq(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for fn in fw.functions:
        if not fn.name.endswith("_IRQHandler"):
            continue
        for ln, text in fn.body_lines():
            if _IRQ_DISABLE.search(text):
                out.append(Finding(
                    "interrupt-safety", "error", fn.rel, ln,
                    f"在 {fn.name} 里关闭中断使能，中断处理完 MCU 将不再响应",
                    "错误中断里只清标志、置错误态；确需停用请在主循环里做，并留恢复路径",
                ))
    return out


# -- R-BIT-001 ---------------------------------------------------------------


_ASSIGN_FIELD = re.compile(
    r"\b(?P<var>[A-Za-z_]\w*)\s*\.\s*(?P<field>[A-Za-z_]\w*)\s*(?P<op>\|=|=)\s*(?P<expr>[^;]+);"
)
# 注意前面的 (?<![\w.])：避免把 reg_0x27_val 里的 0x27 当成常量
_INT_LITERAL = re.compile(r"(?<![\w.])0[xX][0-9A-Fa-f]+|(?<![\w.])\b\d+\b")


def rule_bitfield_truncation(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for rel, line, text in fw.code_lines():
        m = _ASSIGN_FIELD.search(text)
        if not m:
            continue
        st = fw.struct_of(m.group("var"))
        if st is None:
            continue
        bits = st.bitfield_width(m.group("field"))
        if bits is None:
            continue
        limit = (1 << bits) - 1
        values = []
        for lit in _INT_LITERAL.findall(m.group("expr")):
            try:
                values.append(int(lit, 0))
            except ValueError:
                continue
        if not values:
            continue
        worst = max(values)
        if worst > limit:
            out.append(Finding(
                "bitfield-truncation", "error", rel, line,
                f"{m.group('var')}.{m.group('field')} 是 {bits} 位位域，被赋值为 "
                f"{worst:#x}（能存的最大值 {limit:#x}），高位全部丢失",
                f"{st.name} 里该字段声明为 {bits} bit；要么加宽字段，要么把表达式搬到 uint8_t 变量后再判断",
            ))
    return out


# -- R-SHADOW-001 ------------------------------------------------------------


_GLOBAL_DECL = re.compile(
    r"^(?:static\s+|volatile\s+|const\s+)*(?:struct\s+[A-Za-z_]\w*|union\s+[A-Za-z_]\w*|"
    r"[A-Za-z_]\w*)\s+(?P<var>[A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:=\s*[^;]*)?;\s*$"
)
# 只关心「局部数组遮蔽全局」：同名的局部标量（如 uint8_t st = f();）是常见且无害的写法
_LOCAL_ARRAY_DECL = re.compile(
    r"^\s*(?:static\s+)?(?:const\s+)?(?:unsigned\s+)?"
    r"(?:u?int\d+_t|char|short|long|int|float|double)\s+"
    r"(?P<var>[A-Za-z_]\w*)\s*\[[^\]]*\]\s*(?:=|\{|;)"
)


def rule_variable_shadowing(fw: Firmware, _: Settings) -> Iterable[Finding]:
    globals_: dict[tuple[str, str], tuple[str, int]] = {}
    for f in fw.files:
        if not f.rel.endswith(".c"):
            continue
        for idx, line in enumerate(f.lines, start=1):
            if not line or line[0] in " \t":
                continue  # 只看顶格声明
            m = _GLOBAL_DECL.match(line)
            if m:
                globals_.setdefault((f.project, m.group("var")), (f.rel, idx))
    if not globals_:
        return []
    out = []
    for fn in fw.functions:
        project = fn.rel.split("/", 1)[0]
        for ln, text in fn.body_lines():
            m = _LOCAL_ARRAY_DECL.match(text)
            if not m:
                continue
            var = m.group("var")
            hit = globals_.get((project, var))
            if hit is None:
                continue
            grel, gline = hit
            out.append(Finding(
                "variable-shadowing", "error", fn.rel, ln,
                f"局部数组 {var} 与全局变量同名（{grel}:{gline}），"
                "函数内对它的读写不会作用到全局变量上",
                "改局部变量名；这类遮蔽会让初始化/上报代码静默失效",
            ))
    return out


# -- R-DUP-001 ---------------------------------------------------------------


def rule_duplicate_macro(fw: Firmware, _: Settings) -> Iterable[Finding]:
    """同一工程内同名宏给了不同值 —— 编译单元之间会看到不同常量。"""
    grouped: dict[tuple[str, str], list] = {}
    for d in fw.defines:
        project = d.rel.split("/", 1)[0]
        grouped.setdefault((project, d.name), []).append(d)
    out = []
    for (project, name), items in grouped.items():
        values = {(d.value or "").strip() for d in items}
        if len(values) <= 1 or len(items) < 2:
            continue
        detail = " / ".join(f"{d.rel}:{d.line}={d.value}" for d in items[:3])
        out.append(Finding(
            "duplicate-macro", "error", items[0].rel, items[0].line,
            f"{project} 工程内 {name} 有 {len(values)} 种定义：{detail}",
            "同一常量在两处头文件里给了不同值，哪个先被 include 就用哪个",
        ))
    return out


# -- R-FLASH-001 -------------------------------------------------------------


def rule_flash_magic_literal(fw: Firmware, _: Settings) -> Iterable[Finding]:
    """硬编码 Flash 地址：能跑，但改分区时容易漏改。只做提示，不阻断。"""
    per_file: dict[str, list[tuple[int, str]]] = {}
    for rel, line, literal in fw.flash_literals():
        per_file.setdefault(rel, []).append((line, literal))
    out = []
    for rel, items in sorted(per_file.items()):
        literals = sorted({lit.lower() for _, lit in items})
        line = items[0][0]
        out.append(Finding(
            "flash-magic-literal", "info", rel, line,
            f"{len(items)} 处硬编码 Flash 地址（{', '.join(literals[:6])}"
            f"{'…' if len(literals) > 6 else ''}）",
            "建议统一走 bootloader.h 的宏，或加一句注释说明这个地址属于哪个分区",
        ))
    return out


# -- R-OTA-001 ---------------------------------------------------------------


def rule_ota_flag_never_set(fw: Firmware, _: Settings) -> Iterable[Finding]:
    if list(fw.find_code(r"st\s*\.\s*ota_ok\s*=\s*OTA_OK")):
        return []
    out = []
    for rel, line, raw in fw.raw_lines():
        stripped = raw.strip()
        if not stripped.startswith("//"):
            continue
        if "ota_ok" in stripped and "OTA_OK" in stripped:
            out.append(Finding(
                "ota-flag-never-set", "warning", rel, line,
                "「升级完成置 OTA_OK」的赋值被注释掉了，Boot 到点不会自动跳转",
                "升级流程依赖上位机额外发 0x0011 复位；若是有意为之，请在文档里写明",
            ))
    return out


# -- R-RET-001 ---------------------------------------------------------------


_GUARD = re.compile(
    r"if\s*\(\s*(?P<var>[A-Za-z_]\w*(?:\s*\.\s*[A-Za-z_]\w*)*)\s*<\s*(?P<num>\d+)\s*\)\s*\{"
)


def rule_unchecked_length(fw: Firmware, _: Settings) -> Iterable[Finding]:
    """长度不足时只置错误态没 return，随后用 len-N 当下标。"""
    out = []
    for fn in fw.functions:
        body = fn.body
        for m in _GUARD.finditer(body):
            var, num = m.group("var"), int(m.group("num"))
            block = _extract_block(body, m.end() - 1)
            if re.search(r"\b(return|goto|continue|break)\b", block):
                continue
            tail = body[m.end():]
            parts = re.split(r"\s*\.\s*", var)
            idx_pat = r"\s*\.\s*".join(re.escape(p) for p in parts)
            hit = re.search(rf"\[\s*{idx_pat}\s*-\s*{num}\s*\]", tail)
            if not hit:
                continue
            line = _line_of_offset(body, fn.body_start_line, m.end() + hit.start())
            out.append(Finding(
                "unchecked-length", "warning", fn.rel, line,
                f"{var} < {num} 的分支里没有 return，下面仍用 {var}-{num} 当下标",
                "长度检查失败必须 return（或跳到统一出口），否则负下标越界读",
            ))
    return out


# -- R-STR-001 ---------------------------------------------------------------


_UNBOUNDED_COPY = re.compile(r"\b(?:strcpy|strcat|sprintf|gets)\s*\(")


def rule_unbounded_copy(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for rel, line, text in fw.code_lines():
        m = _UNBOUNDED_COPY.search(text)
        if not m:
            continue
        out.append(Finding(
            "unbounded-copy", "warning", rel, line,
            f"使用无长度上限的 {m.group(0).rstrip('(')}()",
            "改 snprintf / memcpy + 长度校验；固件里写穿相邻字段的后果比 PC 上严重",
        ))
    return out


# -- R-BUSY-001 --------------------------------------------------------------


_FLAG_WAIT = re.compile(r"\bwhile\s*\([^)]*_flag_get\s*\(")


def rule_busy_wait_no_timeout(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for fn in fw.functions:
        body = fn.body
        m = _FLAG_WAIT.search(body)
        if not m:
            continue
        if re.search(r"\b(?:timeout|retry|deadline|wait_ms)\w*\b", body):
            continue
        line = _line_of_offset(body, fn.body_start_line, m.start())
        out.append(Finding(
            "busy-wait-no-timeout", "warning", fn.rel, line,
            f"{fn.name} 里用 while 死等硬件标志，且没有超时变量",
            "加最大等待次数；对端掉线时这里会把整个主循环（含喂狗）卡死",
        ))
    return out


# -- R-GUARD-001 -------------------------------------------------------------


def rule_header_guard(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for f in fw.files:
        if not f.rel.endswith(".h"):
            continue
        if re.search(r"^\s*#\s*(?:ifndef|pragma\s+once)", f.code, re.MULTILINE):
            continue
        out.append(Finding(
            "header-guard-missing", "warning", f.rel, 1,
            "头文件没有 include guard（#ifndef / #pragma once）",
            "重复 include 会导致重复定义；加三行保护即可",
        ))
    return out


# -- R-REGION-001 ------------------------------------------------------------


def rule_flash_regions(fw: Firmware, _: Settings) -> Iterable[Finding]:
    out = []
    for chk in flashmap.check_expected_defines(fw):
        if not chk.ok:
            shown = f"{chk.actual:#010x}" if chk.actual is not None else "无法解析"
            out.append(Finding(
                "flash-region-consistency", "error", chk.rel, None,
                f"{chk.name} = {shown}，与分区表期望 "
                f"{chk.expected:#010x} 不一致" if chk.expected else f"{chk.name} 缺失或无法解析",
                "分区地址是 Boot/App 的共同契约，改一处必须改另一处",
            ))
    layout = flashmap.check_app_flag_page_layout(fw)
    if not layout["ok"]:
        out.append(Finding(
            "flash-region-consistency", "error", layout.get("file", "app"), None,
            f"CHECK_A_OR_B 不在标志页：{layout['detail']}",
            "App 用这个地址判断「当前是 A 样还是拓展 Boot」，落错区会误判",
        ))
    for problem in flashmap.check_regions_cover_all_flash(fw):
        out.append(Finding(
            "flash-region-consistency", "error", "fwci/flashmap.py", None, problem,
            "分区表与源码宏必须严丝合缝",
        ))
    return out


RULES: tuple[RuleSpec, ...] = (
    RuleSpec("watchdog-not-armed", "看门狗是否真的启动", "error", rule_watchdog_never_armed),
    RuleSpec("interrupt-safety", "中断里关闭中断使能", "error", rule_interrupt_disable_in_irq),
    RuleSpec("bitfield-truncation", "位域宽度是否装得下赋值", "error", rule_bitfield_truncation),
    RuleSpec("variable-shadowing", "局部变量遮蔽全局", "error", rule_variable_shadowing),
    RuleSpec("duplicate-macro", "同一工程内宏定义冲突", "error", rule_duplicate_macro),
    RuleSpec("flash-region-consistency", "分区表与源码宏一致", "error", rule_flash_regions),
    RuleSpec("flash-magic-literal", "硬编码 Flash 地址", "info", rule_flash_magic_literal),
    RuleSpec("ota-flag-never-set", "升级完成标志从未置位", "warning", rule_ota_flag_never_set),
    RuleSpec("unchecked-length", "长度检查后未 return", "warning", rule_unchecked_length),
    RuleSpec("unbounded-copy", "无界字符串拷贝", "warning", rule_unbounded_copy),
    RuleSpec("busy-wait-no-timeout", "死等硬件标志无超时", "warning", rule_busy_wait_no_timeout),
    RuleSpec("header-guard-missing", "头文件缺少 include guard", "warning", rule_header_guard),
)


def run_rules(fw: Firmware, settings: Settings) -> list[Finding]:
    """跑全部启用规则，去重并套用豁免清单。"""
    findings: list[Finding] = []
    seen: set[tuple] = set()
    for spec in RULES:
        if not settings.rule_enabled(spec.id):
            continue
        for f in spec.check(fw, settings):
            key = (f.rule, f.rel, f.line, f.message)
            if key in seen:
                continue
            seen.add(key)
            if settings.is_waived(f.rule, f.rel, f.line):
                continue
            findings.append(f)
    findings.sort(key=lambda f: (SEVERITY_ORDER.get(f.severity, 9), f.rule, f.rel, f.line or 0))
    return findings


def summarize(findings: list[Finding]) -> dict[str, int]:
    counts = {"error": 0, "warning": 0, "info": 0}
    for f in findings:
        counts[f.severity] = counts.get(f.severity, 0) + 1
    return counts


def blocking(findings: list[Finding]) -> list[Finding]:
    return [f for f in findings if f.severity == "error"]


def split_expected(
    findings: list[Finding], settings: Settings
) -> tuple[dict[str, list[Finding]], list[Finding]]:
    """拆成「已知缺陷基线内」与「新增/未登记」，门禁只看后者。"""
    expected: dict[str, list[Finding]] = {}
    unexpected: list[Finding] = []
    for f in findings:
        defect = settings.defect_for(f)
        if defect is None:
            unexpected.append(f)
        else:
            expected.setdefault(defect["id"], []).append(f)
    return expected, unexpected
