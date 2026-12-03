"""健壮的 BibTeX 解析器（字符级扫描，支持嵌套花括号与 @string 宏）。

不做完整 BibTeX 语义（无宏展开执行），但覆盖真实文献库常见写法：
- @article{key, ...} / @article(key, ...)
- 字段值：{...}（可嵌套）、"..."、裸标识符/数字、a # b 拼接
- @string{name = "value"} 宏（用于拼接展开）
- @preamble / @comment 与条目外的 % 注释
- 解析错误按条目跳过，不中断整库加载
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from bib_model import BibEntry


@dataclass
class ParseIssue:
    line: int
    message: str


@dataclass
class ParseResult:
    entries: List[BibEntry] = field(default_factory=list)
    issues: List[ParseIssue] = field(default_factory=list)
    macros: Dict[str, str] = field(default_factory=dict)


def _line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def _skip_ws_comments(text: str, i: int, n: int) -> int:
    """跳过空白与条目外的 % 注释。"""
    while i < n:
        c = text[i]
        if c.isspace():
            i += 1
        elif c == "%":
            while i < n and text[i] != "\n":
                i += 1
        else:
            break
    return i


def _read_balanced(text: str, i: int, n: int, open_ch: str, close_ch: str) -> Tuple[str, int]:
    """i 指向 open_ch；返回内部文本（不含外层）与结束后的下标。"""
    assert text[i] == open_ch
    depth = 0
    out: List[str] = []
    while i < n:
        c = text[i]
        if c == open_ch:
            depth += 1
            if depth > 1:
                out.append(c)
        elif c == close_ch:
            depth -= 1
            if depth == 0:
                return "".join(out), i + 1
            out.append(c)
        elif c == "\\" and i + 1 < n:
            # 保留转义对，避免 \{ \} 干扰配对
            out.append(c)
            out.append(text[i + 1])
            i += 2
            continue
        else:
            out.append(c)
        i += 1
    raise ValueError("未闭合的括号")


def _read_quoted(text: str, i: int, n: int) -> Tuple[str, int]:
    """i 指向引号；返回引号内文本与结束后的下标。"""
    assert text[i] == '"'
    i += 1
    out: List[str] = []
    while i < n:
        c = text[i]
        if c == '"':
            return "".join(out), i + 1
        if c == "\\" and i + 1 < n:
            out.append(c)
            out.append(text[i + 1])
            i += 2
            continue
        out.append(c)
        i += 1
    raise ValueError("未闭合的引号")


def _read_bare(text: str, i: int, n: int) -> Tuple[str, int]:
    """读取裸值：直到逗号、右括号或 # 拼接符。"""
    start = i
    while i < n and text[i] not in ",#})":
        i += 1
    return text[start:i].strip(), i


def _read_value(text: str, i: int, n: int, macros: Dict[str, str]) -> Tuple[str, int]:
    """读取字段值（含 # 拼接），返回展开后的字符串。"""
    parts: List[str] = []
    i = _skip_ws_comments(text, i, n)
    if i >= n:
        raise ValueError("字段值缺失")
    if text[i] == "{":
        val, i = _read_balanced(text, i, n, "{", "}")
        parts.append(val)
    elif text[i] == '"':
        val, i = _read_quoted(text, i, n)
        parts.append(val)
    else:
        val, i = _read_bare(text, i, n)
        parts.append(macros.get(val.lower(), val))
    while True:
        j = _skip_ws_comments(text, i, n)
        if j < n and text[j] == "#":
            j = _skip_ws_comments(text, j + 1, n)
            if j >= n:
                break
            if text[j] == "{":
                val, j = _read_balanced(text, j, n, "{", "}")
            elif text[j] == '"':
                val, j = _read_quoted(text, j, n)
            else:
                val, j = _read_bare(text, j, n)
                val = macros.get(val.lower(), val)
            parts.append(val)
            i = j
        else:
            break
    return "".join(parts), i


def parse_bib(text: str) -> ParseResult:
    """解析 BibTeX 文本；单个条目失败只记 issue 并继续。"""
    result = ParseResult()
    n = len(text)
    i = _skip_ws_comments(text, 0, n)
    while i < n:
        if text[i] != "@":
            # 条目外自由文本，跳过到下一行
            nl = text.find("\n", i)
            i = n if nl == -1 else nl + 1
            i = _skip_ws_comments(text, i, n)
            continue
        at_pos = i
        i += 1
        start = i
        while i < n and (text[i].isalnum() or text[i] in "_-"):
            i += 1
        entry_type = text[start:i].lower()
        i = _skip_ws_comments(text, i, n)
        if i >= n or text[i] not in "{(":
            result.issues.append(ParseIssue(_line_of(text, at_pos), f"@ 后缺少括号：{entry_type!r}"))
            i = _skip_ws_comments(text, i + 1 if i < n else i, n)
            continue
        open_ch = text[i]
        close_ch = "}" if open_ch == "{" else ")"
        try:
            body, i = _read_balanced(text, i, n, open_ch, close_ch)
        except ValueError as exc:
            result.issues.append(ParseIssue(_line_of(text, at_pos), str(exc)))
            break

        if entry_type in ("string", "preamble", "comment"):
            if entry_type == "string":
                m = re.match(r"\s*([\w-]+)\s*=\s*(.+)$", body, re.S)
                if m:
                    try:
                        val, _ = _read_value(m.group(2), 0, len(m.group(2)), result.macros)
                        result.macros[m.group(1).lower()] = val
                    except ValueError:
                        pass
            continue

        # 条目体：key, 然后 field = value 列表
        m = re.match(r"\s*([^,\s]+)\s*,?(.*)$", body, re.S)
        if not m:
            result.issues.append(ParseIssue(_line_of(text, at_pos), "条目缺少 citation key"))
            continue
        key = m.group(1).strip()
        rest = m.group(2)
        fields: Dict[str, str] = {}
        j = _skip_ws_comments(rest, 0, len(rest))
        while j < len(rest):
            fname_start = j
            while j < len(rest) and rest[j] != "=":
                j += 1
            if j >= len(rest):
                break
            fname = rest[fname_start:j].strip().lower()
            j += 1
            try:
                val, j = _read_value(rest, j, len(rest), result.macros)
            except ValueError as exc:
                result.issues.append(ParseIssue(_line_of(text, at_pos), f"字段 {fname}: {exc}"))
                break
            if fname and val:
                fields[fname] = val.strip()
            j = _skip_ws_comments(rest, j, len(rest))
            if j < len(rest) and rest[j] == ",":
                j += 1
            j = _skip_ws_comments(rest, j, len(rest))

        entry = BibEntry(type=entry_type or "misc", key=key,
                         fields={"type": entry_type or "misc", "key": key, **fields})
        result.entries.append(entry)

    return result


def write_bib(entries: list, header: str = "% PaperStudio 文献库\n") -> str:
    """把条目列表序列化为 .bib。"""
    return header + "\n\n".join(e.to_bib() for e in entries) + "\n"
