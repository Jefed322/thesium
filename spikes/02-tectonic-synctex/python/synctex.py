# -*- coding: utf-8 -*-
"""SyncTeX 解析器：支持正反向搜索。

对应 C++ 版 src/compile/SyncTexParser.{h,cpp}。

SyncTeX 记录语法（XeTeX/Tectonic 输出）：
    [page,row:line,column:x,y,w,h
其中：
    page   = PDF 页码（1-based）
    row    = 源码行号（1-based）——注意此处"row"指源码行
    line   = PDF 垂直位置 y，scaled point（÷65536 得 pt）
    column = PDF 水平位置 x，scaled point（÷65536 得 pt）

据此：
    正向（源码→PDF）：按源码行找记录，取其 PDF 坐标。
    反向（PDF→源码）：按 PDF 坐标找最近记录，返回源码行。
"""
from __future__ import annotations
import gzip
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional

SCALED = 65536  # synctex 坐标单位 → pt


@dataclass
class SyncPoint:
    page: int       # 1-based PDF 页码
    line: int       # 1-based 源码行
    x: float        # PDF x 坐标（pt）
    y: float        # PDF y 坐标（pt）
    column: int = 1  # 源码列（synctex 主要记录行，列常为 1）

    def to_dict(self):
        return {"page": self.page, "line": self.line,
                "x": round(self.x, 2), "y": round(self.y, 2),
                "column": self.column}


# 记录起始符：[ ( g h l k r $ ) ] { } 后跟 page,row:line,column
_RECORD = re.compile(
    r"[\[\(\$ghlrk](\d+),(\d+):(\d+),(\d+)")


class SyncTexIndex:
    def __init__(self, points: List[SyncPoint] = None):
        self.points: List[SyncPoint] = points or []
        self.by_line: Dict[int, List[SyncPoint]] = {}
        self.by_page: Dict[int, List[SyncPoint]] = {}
        for pt in self.points:
            self.by_line.setdefault(pt.line, []).append(pt)
            self.by_page.setdefault(pt.page, []).append(pt)

    @classmethod
    def parse_file(cls, path: str | Path) -> "SyncTexIndex":
        path = Path(path)
        if not path.exists():
            return cls()
        if path.suffix == ".gz":
            raw = gzip.open(path, "rt", encoding="utf-8", errors="replace").read()
        else:
            raw = path.read_text(encoding="utf-8", errors="replace")
        return cls.parse_text(raw)

    @classmethod
    def parse_text(cls, text: str) -> "SyncTexIndex":
        points: List[SyncPoint] = []
        seen = set()
        for m in _RECORD.finditer(text):
            page, source_line, pdf_y, pdf_x = map(int, m.groups())
            key = (page, source_line, pdf_x, pdf_y)
            if key in seen:
                continue
            seen.add(key)
            points.append(SyncPoint(
                page=page, line=source_line,
                x=pdf_x / SCALED, y=pdf_y / SCALED))
        points.sort(key=lambda p: (p.page, p.line, p.y, p.x))
        return cls(points)

    # ---------------- 正向：源码 → PDF ----------------
    def forward(self, line: int, column: int = 1) -> Optional[SyncPoint]:
        """给定 1-based 源码行，返回该行首个 PDF 位置。"""
        candidates = self.by_line.get(line)
        if not candidates:
            nearest = min(self.by_line.keys(), key=lambda l: abs(l - line), default=None)
            if nearest is None:
                return None
            candidates = self.by_line[nearest]
        # 取该行 y 最大（最靠下）的记录：避开 \begin{env} 与首行共享锚点的歧义
        return max(candidates, key=lambda p: (p.y, p.x))

    # ---------------- 反向：PDF → 源码 ----------------
    def backward(self, page: int, x: float, y: float) -> Optional[SyncPoint]:
        """给定 PDF 页码与坐标（pt），返回最近的源码行。"""
        candidates = self.by_page.get(page)
        if not candidates:
            return None
        # 欧氏距离最近（x/y 均为 pt）
        return min(candidates, key=lambda p: (p.x - x) ** 2 + (p.y - y) ** 2)

    def stats(self) -> dict:
        return {
            "total": len(self.points),
            "lines": len(self.by_line),
            "pages": len(self.by_page),
            "line_range": [min(self.by_line), max(self.by_line)] if self.by_line else None,
        }
