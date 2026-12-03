"""引用服务：扫描/插入 \\cite{}、悬停标签、断链检测。"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from bib_model import BibEntry
from library import LocalLibrary

# 支持 cite / citep / citet / autocite / parencite / textcite
_CITE_RE = re.compile(r"\\(?:auto|paren|text)?cite[p|t]?\s*\{([^{}]*)\}")
_KEY_SPLIT_RE = re.compile(r"\s*,\s*")


@dataclass
class CiteOccurrence:
    command: str
    keys: List[str]
    start: int                 # 整个 \cite{...} 的起始 offset
    end: int                   # 结束 offset（不含）

    def display(self) -> str:
        return "\\" + self.command + "{" + ",".join(self.keys) + "}"


@dataclass
class HealthReport:
    occurrences: List[CiteOccurrence] = field(default_factory=list)
    missing: Dict[str, List[int]] = field(default_factory=dict)  # key -> 出现行号
    unreferenced: List[str] = field(default_factory=list)

    @property
    def ok(self) -> bool:
        return not self.missing


def scan_citations(source: str) -> List[CiteOccurrence]:
    out: List[CiteOccurrence] = []
    for m in _CITE_RE.finditer(source):
        command = m.group(0)[1:].split("{", 1)[0].strip()
        keys = [k.strip() for k in _KEY_SPLIT_RE.split(m.group(1)) if k.strip()]
        out.append(CiteOccurrence(command, keys, m.start(), m.end()))
    return out


def citation_at(source: str, offset: int) -> Optional[CiteOccurrence]:
    for occ in scan_citations(source):
        if occ.start <= offset < occ.end:
            return occ
    return None


def check_health(source: str, library: LocalLibrary) -> HealthReport:
    report = HealthReport()
    cited: set[str] = set()
    for occ in scan_citations(source):
        report.occurrences.append(occ)
        for key in occ.keys:
            cited.add(key)
            if library.get(key) is None:
                line = source.count("\n", 0, occ.start) + 1
                report.missing.setdefault(key, []).append(line)
    for entry in library.all():
        if entry.key not in cited:
            report.unreferenced.append(entry.key)
    return report


def insert_citation(source: str, offset: int, keys: List[str], command: str = "cite") -> Tuple[str, int]:
    """在 offset 处插入 \\cite{key1,key2}，返回 (新源码, 插入后的光标位置)。

    若光标已位于一个 \\cite 内，则合并 keys（去重并保持顺序）。
    """
    clean = [k.strip() for k in keys if k and k.strip()]
    if not clean:
        return source, offset
    existing = citation_at(source, offset)
    if existing:
        merged = list(existing.keys)
        for k in clean:
            if k not in merged:
                merged.append(k)
        text = "\\" + existing.command + "{" + ",".join(merged) + "}"
        # 光标落在右花括号之前，处于 cite 区间内，便于继续添加 key
        return source[:existing.start] + text + source[existing.end:], existing.start + len(text) - 1
    text = "\\" + command + "{" + ",".join(clean) + "}"
    return source[:offset] + text + source[offset:], offset + len(text) - 1


def format_label(entries: List[BibEntry], style: str = "numeric") -> str:
    """悬停/可视化标签。numeric 用 [序号]，author-year 用 (作者 年份)。"""
    if not entries:
        return "[?]"
    if style == "author-year":
        first = entries[0]
        surname = first.authors[0] if first.authors else "未知"
        return f"({surname} {first.year})".strip()
    nums = [str(i + 1) for i in range(len(entries))]
    return "[" + ",".join(nums) + "]"


def remove_citation(source: str, occurrence: CiteOccurrence) -> str:
    return source[:occurrence.start] + source[occurrence.end:]
