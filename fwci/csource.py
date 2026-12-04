"""极简 C 源码解析。

只做静态检查需要的那几件事，刻意保持简单、零依赖、可解释：
    - 去掉注释与字符串，得到「裸代码」，行号与原文一一对应
    - 收集 #define（名称、原始表达式、文件、行号）
    - 收集函数定义（名字、返回类型、参数、函数体、起止行）
    - 收集 struct 字段（含位域宽度）

不追求完整 C 语法：这套固件是 Keil/AC6 编译的规整代码，够用即可。
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

# ---------------------------------------------------------------------------
# 去注释 / 去字面量
# ---------------------------------------------------------------------------


def strip_noncode(text: str) -> str:
    """把注释和字符串/字符字面量替换成等长空格，保留换行以维持行号。"""
    out: list[str] = []
    i, n = 0, len(text)
    state = "code"  # code | line_comment | block_comment | string | char
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "code":
            if ch == "/" and nxt == "/":
                state, i = "line_comment", i + 2
                out.append("  ")
                continue
            if ch == "/" and nxt == "*":
                state, i = "block_comment", i + 2
                out.append("  ")
                continue
            if ch == '"':
                state, i = "string", i + 1
                out.append(" ")
                continue
            if ch == "'":
                state, i = "char", i + 1
                out.append(" ")
                continue
            out.append(ch)
            i += 1
            continue
        if state == "line_comment":
            if ch == "\n":
                state = "code"
                out.append("\n")
            else:
                out.append(" ")
            i += 1
            continue
        if state == "block_comment":
            if ch == "*" and nxt == "/":
                state, i = "code", i + 2
                out.append("  ")
                continue
            out.append("\n" if ch == "\n" else " ")
            i += 1
            continue
        # string / char
        if ch == "\\":
            out.append("  " if nxt else " ")
            i += 2
            continue
        if (state == "string" and ch == '"') or (state == "char" and ch == "'"):
            state = "code"
            out.append(" ")
            i += 1
            continue
        if ch == "\n":  # 未闭合字面量，防止吃掉后面所有代码
            state = "code"
            out.append("\n")
            i += 1
            continue
        out.append(" ")
        i += 1
    return "".join(out)


# ---------------------------------------------------------------------------
# 数据结构
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Define:
    name: str
    value: str  # 原始表达式（已去注释）
    rel: str
    line: int


@dataclass
class Function:
    name: str
    return_type: str
    args: str
    rel: str
    start_line: int  # 签名所在行
    body_start_line: int  # 左大括号所在行
    end_line: int
    body: str  # 裸代码形式的函数体（含大括号）
    code: str  # 整段裸代码（签名 + 函数体）

    def body_lines(self) -> list[tuple[int, str]]:
        """(绝对行号, 该行代码) 列表，便于定位。"""
        lines = self.body.splitlines()
        return [(self.body_start_line + k, ln) for k, ln in enumerate(lines)]


@dataclass(frozen=True)
class Field:
    name: str
    type: str
    bits: int | None  # 位域宽度；非位域为 None
    line: int


@dataclass
class Struct:
    name: str
    rel: str
    line: int
    fields: list[Field] = field(default_factory=list)
    aliases: tuple[str, ...] = ()

    def bitfield_width(self, field_name: str) -> int | None:
        for f in self.fields:
            if f.name == field_name:
                return f.bits
        return None

    def names(self) -> tuple[str, ...]:
        return (self.name, *self.aliases)


# ---------------------------------------------------------------------------
# 单个文件的解析
# ---------------------------------------------------------------------------

_DEFINE_RE = re.compile(r"^\s*#\s*define\s+([A-Za-z_]\w*)(\s+.*)?$")

_KEYWORDS = {
    "if", "for", "while", "switch", "else", "do", "return", "sizeof", "case",
    "goto", "break", "continue", "default", "typedef", "struct", "union", "enum",
}

# 函数定义 = 「名字 (参数表) {」，参数表内不含括号（函数指针参数会被跳过）
_FUNC_DEF_RE = re.compile(r"(?P<name>[A-Za-z_]\w*)\s*\((?P<args>[^()]*)\)\s*\{")
_ATTR_RE = re.compile(r"__attribute__\s*\(\(.*?\)\)", re.DOTALL)
_STORAGE_RE = re.compile(r"\b(?:static|inline|extern|__weak|__WEAK|__INLINE)\b")

_STRUCT_DEF_RE = re.compile(r"\b(?:typedef\s+)?struct\s*(?P<tag>[A-Za-z_]\w*)?\s*\{")
_STRUCT_HEAD_RE = re.compile(r"\b(?:typedef\s+)?struct\s*(?P<name>[A-Za-z_]\w*)?\s*\{")
_STRUCT_TAIL_RE = re.compile(r"^\s*\}\s*(?P<name>[A-Za-z_]\w*)\s*;")
_FIELD_RE = re.compile(
    r"^\s*(?P<type>(?:unsigned\s+|signed\s+)?[A-Za-z_]\w*(?:\s+[A-Za-z_]\w*)*[\s\*]+)"
    r"(?P<name>[A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?::\s*(?P<bits>\d+))?\s*;"
)


class CFile:
    """一个 .c / .h 文件。"""

    def __init__(self, path: Path, rel: str, project: str) -> None:
        self.path = path
        self.rel = rel
        self.project = project
        raw = path.read_text(encoding="utf-8", errors="replace")
        self.text = raw
        self.code = strip_noncode(raw)
        self._code_lines = self.code.splitlines()
        self._defines: list[Define] | None = None
        self._functions: list[Function] | None = None
        self._structs: list[Struct] | None = None

    # -- 行访问 ------------------------------------------------------------
    def code_line(self, lineno: int) -> str:
        """1 基行号的裸代码。"""
        if 1 <= lineno <= len(self._code_lines):
            return self._code_lines[lineno - 1]
        return ""

    def raw_line(self, lineno: int) -> str:
        lines = self.text.splitlines()
        if 1 <= lineno <= len(lines):
            return lines[lineno - 1]
        return ""

    @property
    def lines(self) -> list[str]:
        return self._code_lines

    # -- 宏 ---------------------------------------------------------------
    @property
    def defines(self) -> list[Define]:
        if self._defines is not None:
            return self._defines
        found: list[Define] = []
        for idx, line in enumerate(self._code_lines, start=1):
            m = _DEFINE_RE.match(line)
            if not m:
                continue
            name = m.group(1)
            value = (m.group(2) or "").strip()
            # 续行（宏体带反斜杠）合并
            cursor = idx
            while value.endswith("\\") and cursor < len(self._code_lines):
                value = value[:-1].rstrip()
                nxt = self._code_lines[cursor]
                value = f"{value} {nxt.strip()}".strip()
                cursor += 1
            found.append(Define(name=name, value=value, rel=self.rel, line=idx))
        self._defines = found
        return found

    # -- 函数 -------------------------------------------------------------
    @property
    def functions(self) -> list[Function]:
        if self._functions is not None:
            return self._functions
        self._functions = _parse_functions(self)
        return self._functions

    def function(self, name: str) -> Function | None:
        for fn in self.functions:
            if fn.name == name:
                return fn
        return None

    # -- 结构体 -----------------------------------------------------------
    @property
    def structs(self) -> list[Struct]:
        if self._structs is not None:
            return self._structs
        self._structs = _parse_structs(self)
        return self._structs

    def struct(self, name: str) -> Struct | None:
        for st in self.structs:
            if st.name == name:
                return st
        return None


def _skip_to_brace(code_lines: list[str], start: int) -> int | None:
    """从 start（0 基）开始找第一行含 '{' 的行，最多看 6 行。"""
    for k in range(start, min(start + 6, len(code_lines))):
        if "{" in code_lines[k]:
            return k
    return None


def _match_brace(code_lines: list[str], open_idx: int) -> int | None:
    """从含 '{' 的行开始做括号计数，返回闭合行（0 基）。"""
    depth = 0
    started = False
    for k in range(open_idx, len(code_lines)):
        for ch in code_lines[k]:
            if ch == "{":
                depth += 1
                started = True
            elif ch == "}":
                depth -= 1
                if started and depth == 0:
                    return k
    return None


def _line_of(offsets: list[int], pos: int) -> int:
    import bisect

    return bisect.bisect_right(offsets, pos)


def _clean_return_type(segment: str) -> str:
    """把声明片段收拾成返回类型；不像函数声明时返回空串。"""
    seg = _ATTR_RE.sub(" ", segment)
    seg = _STORAGE_RE.sub(" ", seg)
    seg = " ".join(seg.split())
    if not seg or "#" in seg or "=" in seg or ";" in seg:
        return ""
    if seg.endswith(")") or seg.endswith(","):
        return ""
    return seg


def _parse_functions(cf: CFile) -> list[Function]:
    """在整段裸代码里找 `name(args) {`，再按大括号计数切出函数体。"""
    code = cf.code
    lines = cf.lines
    offsets = [0]
    for line in lines:
        offsets.append(offsets[-1] + len(line) + 1)

    out: list[Function] = []
    next_free = 0  # 上一个函数体结束位置，用于定位声明起点
    for m in _FUNC_DEF_RE.finditer(code):
        name = m.group("name")
        if name in _KEYWORDS:
            continue
        head_line = _line_of(offsets, m.start())
        if cf.code_line(head_line).lstrip().startswith("#"):
            continue
        # 声明起点：往前找最近的 ';' 或 '}'（不能跨过上一个函数体）
        search_from = max(next_free, 0)
        cut = max(code.rfind(";", search_from, m.start("name")),
                  code.rfind("}", search_from, m.start("name")))
        decl_start = cut + 1 if cut != -1 else search_from
        ret = _clean_return_type(code[decl_start:m.start("name")])
        if not ret:
            continue
        open_pos = code.index("{", m.end("name") - 1)
        end_pos = _match_brace_pos(code, open_pos)
        if end_pos is None:
            continue
        body_start_line = _line_of(offsets, open_pos)
        end_line = _line_of(offsets, end_pos)
        start_line = _line_of(offsets, decl_start)
        body = code[open_pos:end_pos + 1]
        out.append(
            Function(
                name=name,
                return_type=ret,
                args=" ".join(m.group("args").split()),
                rel=cf.rel,
                start_line=start_line,
                body_start_line=body_start_line,
                end_line=end_line,
                body=body,
                code=code[decl_start:end_pos + 1],
            )
        )
        next_free = end_pos + 1
    return out


def _match_brace_pos(code: str, open_pos: int) -> int | None:
    depth = 0
    for k in range(open_pos, len(code)):
        ch = code[k]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return k
    return None


def _parse_structs(cf: CFile) -> list[Struct]:
    """在整段裸代码里找 `struct [tag] { ... } [typedef_name];`。"""
    code = cf.code
    lines = cf.lines
    offsets = [0]
    for line in lines:
        offsets.append(offsets[-1] + len(line) + 1)

    out: list[Struct] = []
    for m in _STRUCT_DEF_RE.finditer(code):
        tag = (m.group("tag") or "").strip()
        open_pos = m.end() - 1
        end_pos = _match_brace_pos(code, open_pos)
        if end_pos is None:
            continue
        tail_start = end_pos + 1
        tail_end = code.find(";", tail_start)
        if tail_end == -1:
            continue
        tail = " ".join(code[tail_start:tail_end].split())
        name = tail or tag
        if not name:
            continue
        open_line = _line_of(offsets, open_pos)
        end_line = _line_of(offsets, end_pos)
        fields: list[Field] = []
        for k in range(open_line, min(end_line - 1, len(lines) - 1) + 1):
            fm = _FIELD_RE.match(lines[k])
            if not fm:
                continue
            ftype = " ".join(fm.group("type").split())
            bits = int(fm.group("bits")) if fm.group("bits") else None
            fields.append(Field(name=fm.group("name"), type=ftype, bits=bits, line=k + 1))
        if fields:
            out.append(Struct(name=name, rel=cf.rel, line=open_line, fields=fields,
                              aliases=tuple(a for a in (tag, tail) if a and a != name)))
    return out
