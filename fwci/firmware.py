"""把 Boot 与 App 两个工程合并成一个可查询的「固件」视图。"""

from __future__ import annotations

import fnmatch
import re
from functools import cached_property
from pathlib import Path

from .config import FirmwarePaths
from .csource import CFile, Define, Function, Struct

_REGION_LITERAL = re.compile(r"0x0?8[0-9A-Fa-f]{6}\b")
_DEREF_LITERAL = re.compile(
    r"\(\s*\*\s*\(\s*(?:volatile\s+|const\s+)?[A-Za-z_]\w*\s*\*+\s*\)\s*(0x[0-9A-Fa-f]+)\s*\)"
)


def _matches(rel: str, pattern: str) -> bool:
    """fnmatch 的 `**/` 前缀要能匹配根目录文件。"""
    if fnmatch.fnmatch(rel, pattern):
        return True
    if pattern.startswith("**/") and fnmatch.fnmatch(rel, pattern[3:]):
        return True
    return False


def _keep(rel: str, include: list[str], exclude: list[str]) -> bool:
    if any(_matches(rel, p) for p in exclude):
        return False
    if not include:
        return rel.endswith((".c", ".h"))
    return any(_matches(rel, p) for p in include)


class Firmware:
    """按需解析的固件源码集合。"""

    def __init__(self, paths: FirmwarePaths, include: list[str] | None = None,
                 exclude: list[str] | None = None) -> None:
        self.paths = paths
        self.include = include or ["**/*.c", "**/*.h"]
        self.exclude = exclude or []
        self.files: list[CFile] = []
        for project, root in (("boot", paths.boot), ("app", paths.app)):
            if not root.is_dir():
                continue
            for path in sorted(root.rglob("*")):
                if not path.is_file() or path.suffix not in (".c", ".h"):
                    continue
                rel_local = path.relative_to(root).as_posix()
                rel = f"{project}/{rel_local}"
                if not _keep(rel_local, self.include, self.exclude):
                    continue
                self.files.append(CFile(path, rel, project))
        self.by_rel: dict[str, CFile] = {f.rel: f for f in self.files}

    # -- 统计 --------------------------------------------------------------
    @property
    def ok(self) -> bool:
        return self.paths.ok and bool(self.files)

    @property
    def projects(self) -> set[str]:
        return {f.project for f in self.files}

    def total_bytes(self) -> int:
        return sum(f.path.stat().st_size for f in self.files)

    def inventory(self) -> dict[str, object]:
        """给报告用的清单：规模统计 + 每个文件的体积/行数。"""
        per_project: dict[str, dict[str, int]] = {}
        for project in sorted(self.projects):
            files = [f for f in self.files if f.project == project]
            per_project[project] = {
                "文件数": len(files),
                "字节数": sum(f.path.stat().st_size for f in files),
                "代码行数": sum(len(f.lines) for f in files),
                "函数数": sum(len(f.functions) for f in files),
                "结构体数": sum(len(f.structs) for f in files),
                "宏数": sum(len(f.defines) for f in files),
            }
        return {
            "来源": self.paths.describe(),
            "文件总数": len(self.files),
            "总字节数": self.total_bytes(),
            "函数总数": len(self.functions),
            "结构体总数": len(self.structs),
            "宏总数": len(self.defines),
            "分工程": per_project,
            "文件": [
                {
                    "路径": f.rel,
                    "字节": f.path.stat().st_size,
                    "原始行数": len(f.text.splitlines()),
                    "代码行数": len(f.lines),
                }
                for f in self.files
            ],
        }

    # -- 宏 ---------------------------------------------------------------
    @cached_property
    def defines(self) -> list[Define]:
        out: list[Define] = []
        for f in self.files:
            out.extend(f.defines)
        return out

    @cached_property
    def defmap(self) -> dict[str, Define]:
        """同名宏取第一次出现（boot 先于 app）。"""
        out: dict[str, Define] = {}
        for d in self.defines:
            out.setdefault(d.name, d)
        return out

    def defines_named(self, name: str) -> list[Define]:
        return [d for d in self.defines if d.name == name]

    def defmap_in(self, project: str) -> dict[str, Define]:
        """只取某个工程的宏表（project 取 rel 的第一段：boot / app）。"""
        out: dict[str, Define] = {}
        for d in self.defines:
            if d.rel.split("/", 1)[0] == project:
                out.setdefault(d.name, d)
        return out

    def eval_define_in(self, project: str, name: str) -> int | None:
        """按工程分别求值：契约检查要比较的是「Boot 里的值」和「App 里的值」。

        直接用 eval_define 会查合并后的宏表（同名取第一个），两边永远相等，
        跨工程的一致性检查就形同虚设。
        """
        scope = _ScopedDefines(self.defmap_in(project))
        return scope.eval_define(name)

    def eval_define(self, name: str, _seen: frozenset[str] = frozenset()) -> int | None:
        """尽量把宏表达式求成整数；求不出返回 None。"""
        d = self.defmap.get(name)
        if d is None or name in _seen:
            return None
        return eval_expression(d.value, self, _seen | {name})

    # -- 函数 / 结构体 ------------------------------------------------------
    @cached_property
    def functions(self) -> list[Function]:
        out: list[Function] = []
        for f in self.files:
            out.extend(f.functions)
        return out

    def function(self, name: str) -> Function | None:
        for fn in self.functions:
            if fn.name == name:
                return fn
        return None

    def functions_named(self, name: str) -> list[Function]:
        return [fn for fn in self.functions if fn.name == name]

    @cached_property
    def structs(self) -> list[Struct]:
        out: list[Struct] = []
        for f in self.files:
            out.extend(f.structs)
        return out

    def struct(self, name: str) -> Struct | None:
        for st in self.structs:
            if name in st.names():
                return st
        return None

    # -- 地址宏 / 变量类型 --------------------------------------------------
    def define_address(self, name: str) -> int | None:
        """取「地址类」宏的地址；支持 `(*(uint32_t*)0x08005400)` 这种写法。"""
        d = self.defmap.get(name)
        if d is None:
            return None
        val = eval_expression(d.value, self)
        if val is not None:
            return val
        m = _DEREF_LITERAL.search(d.value)
        return int(m.group(1), 16) if m else None

    @cached_property
    def var_types(self) -> dict[str, str]:
        """变量名 → 结构体类型名。用于判断 `x.field` 属于哪个位域结构。"""
        known: dict[str, str] = {}
        for st in self.structs:
            for n in st.names():
                known.setdefault(n, st.name)
        out: dict[str, str] = {}
        decl = re.compile(
            r"^\s*(?:static\s+|extern\s+|volatile\s+|const\s+)*"
            r"(?P<type>[A-Za-z_]\w*)\s+(?P<var>[A-Za-z_]\w*)\s*;\s*$"
        )
        for f in self.files:
            for line in f.lines:
                m = decl.match(line)
                if m and m.group("type") in known:
                    out.setdefault(m.group("var"), known[m.group("type")])
        return out

    def struct_of(self, var: str) -> Struct | None:
        type_name = self.var_types.get(var)
        return self.struct(type_name) if type_name else None

    # -- 文本检索 -----------------------------------------------------------
    def code_lines(self):
        """(rel, lineno, code_line) 全量遍历。"""
        for f in self.files:
            for idx, line in enumerate(f.lines, start=1):
                yield f.rel, idx, line

    def find_code(self, pattern: str | re.Pattern[str], flags: int = 0):
        regex = re.compile(pattern, flags) if isinstance(pattern, str) else pattern
        for rel, lineno, line in self.code_lines():
            if regex.search(line):
                yield rel, lineno, line.strip()

    def raw_lines(self):
        for f in self.files:
            for idx, line in enumerate(f.text.splitlines(), start=1):
                yield f.rel, idx, line

    def flash_literals(self) -> list[tuple[str, int, str]]:
        """代码里写死的 0x08xxxxxx 常量（不含宏定义行）。"""
        out = []
        for rel, lineno, line in self.code_lines():
            if line.lstrip().startswith("#define"):
                continue
            for m in _REGION_LITERAL.finditer(line):
                out.append((rel, lineno, m.group(0)))
        return out


_NUM = re.compile(r"0[xX][0-9A-Fa-f]+[uUlL]*|\d+[uUlL]*|[A-Za-z_]\w*")
_ALLOWED = re.compile(r"^[0-9a-fA-FxX()+\-*/<>|&~ \t]+$")


class _ScopedDefines:
    """只带一份宏表的求值作用域，供 eval_expression 递归展开使用。"""

    def __init__(self, defmap: dict[str, Define]) -> None:
        self.defmap = defmap

    def eval_define(self, name: str, _seen: frozenset[str] = frozenset()) -> int | None:
        d = self.defmap.get(name)
        if d is None or name in _seen:
            return None
        return eval_expression(d.value, self, _seen | {name})


def eval_expression(expr: str, fw: Firmware, seen: frozenset[str] = frozenset()) -> int | None:
    """把宏/常量表达式求值：展开标识符、去掉强制类型转换与后缀。"""
    text = expr.strip()
    if not text:
        return None
    # 去掉 (uint32_t) / (unsigned int) / (volatile uint8_t *) 之类的强制转换
    text = re.sub(r"\(\s*(?:volatile\s+|const\s+)?(?:unsigned\s+|signed\s+)?"
                  r"(?:u?int\d+_t|int|char|long|short|uint\d+_t)\s*\**\s*\)", "", text)
    # 指针解引用/数组取址这类表达式无法求值
    if "*" in text and re.search(r"\*\s*[A-Za-z_(]", text):
        return None

    def repl(m: re.Match[str]) -> str:
        tok = m.group(0)
        if re.fullmatch(r"0[xX][0-9A-Fa-f]+[uUlL]*", tok):
            return str(int(tok.rstrip("uUlL"), 16))
        if re.fullmatch(r"\d+[uUlL]*", tok):
            return str(int(tok.rstrip("uUlL")))
        val = fw.eval_define(tok, seen)
        if val is None:
            raise KeyError(tok)
        return str(val)

    try:
        expanded = _NUM.sub(repl, text)
    except KeyError:
        return None
    if not _ALLOWED.match(expanded):
        return None
    try:
        return int(eval(expanded, {"__builtins__": {}}, {}))  # noqa: S307 - 仅本地可信源码
    except Exception:
        return None
