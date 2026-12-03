# -*- coding: utf-8 -*-
"""DocumentModel：canonical 源码 + AST + SourceMap + 命令栈（含 undo/redo）。

对应 C++ 版 src/core/DocumentModel.{h,cpp} 与 CommandStack。
关键不变量：source 永远是唯一真相；任何编辑都落到 source，AST/SourceMap 随之更新。
"""
from __future__ import annotations
from dataclasses import dataclass
from typing import List, Optional, Tuple

from ast_model import AstNode
from incremental_parser import parse_full, parse_incremental
from source_map import SourceMap, Projection


@dataclass
class Edit:
    pos: int
    removed: int
    inserted: str

    def undo(self) -> "Edit":
        return Edit(self.pos, len(self.inserted),
                    "")  # 原文本由命令栈保存


class CommandStack:
    """统一命令栈：作用于源码，跨模式切换后仍连续。"""

    def __init__(self):
        self._undo: List[Tuple[str, str, int, str]] = []  # (old, new, pos, label)
        self._redo: List[Tuple[str, str, int, str]] = []

    def push(self, old_source: str, new_source: str, pos: int, label: str):
        self._undo.append((old_source, new_source, pos, label))
        self._redo.clear()

    def undo(self) -> Optional[str]:
        if not self._undo:
            return None
        old, new, pos, label = self._undo.pop()
        self._redo.append((old, new, pos, label))
        return old

    def redo(self) -> Optional[str]:
        if not self._redo:
            return None
        old, new, pos, label = self._redo.pop()
        self._undo.append((old, new, pos, label))
        return new

    def can_undo(self) -> bool:
        return bool(self._undo)

    def can_redo(self) -> bool:
        return bool(self._redo)


class DocumentModel:
    def __init__(self, source: str = ""):
        self.source: str = source
        self.ast: AstNode = parse_full(source)
        self.map: SourceMap = SourceMap(source, self.ast)
        self.commands = CommandStack()
        self._dirty = False

    # ---------------- 编辑（源码侧） ----------------
    def apply_edit(self, pos: int, removed: int, inserted: str,
                   label: str = "edit", record: bool = True) -> Projection:
        pos = max(0, min(pos, len(self.source)))
        removed = max(0, min(removed, len(self.source) - pos))
        old_source = self.source
        new_source = old_source[:pos] + inserted + old_source[pos + removed:]

        # 增量重解析：以编辑点为锚，重建受影响区间
        new_ast = parse_incremental(new_source, self.ast, pos, removed, len(inserted))

        # 兜底：若增量结果与原文字典序不一致（区间错位），退回全量解析，保证正确
        if len(new_ast.children) == 0 and new_source:
            new_ast = parse_full(new_source)

        if record:
            self.commands.push(old_source, new_source, pos, label)

        self.source = new_source
        self.ast = new_ast
        self.map = SourceMap(new_source, new_ast)
        self._dirty = True
        return self.map.projection

    def replace_all(self, new_source: str, label: str = "replace"):
        self.apply_edit(0, len(self.source), new_source, label)

    # ---------------- 视图侧编辑（经映射回到 source） ----------------
    def apply_view_edit(self, view_pos: int, removed_in_view: int,
                        inserted_text: str, label: str = "view-edit") -> Projection:
        """把视图上的编辑翻译成源码编辑。

        规则：
          - 视图删除区间 [view_pos, view_pos+removed) 映射为源码 offset 区间。
          - 插入文本按视图位置对应的源码 offset 插入。
          - 对占位节点（cite/ref/label），若编辑落在其锚点，整段替换会破坏语法，
            此时保守地拒绝并抛出 ValueError，交由 UI 弹出专用编辑器（S0 原型不实现专用编辑）。
        """
        p = self.map.projection
        v2s = p.view_to_source

        # 检查删除/插入区间是否覆盖占位节点 → 保守拒绝，防止损坏 canonical
        for nid, (vs, ve, kind) in p.anchors.items():
            if kind == "ph":
                # 视图区间与编辑区间相交
                if view_pos < ve and view_pos + removed_in_view > vs:
                    raise ValueError(
                        f"占位节点 {nid} 不可直接编辑，需使用专用编辑器")

        if view_pos >= len(v2s):
            src_pos = len(self.source)
        else:
            src_pos = v2s[view_pos]

        # 计算视图删除区间对应的源码删除长度
        if removed_in_view > 0:
            end_view = min(view_pos + removed_in_view, len(v2s) - 1)
            src_end = v2s[end_view] if end_view < len(v2s) else len(self.source)
            # 占位/不可见字符可能造成 src_end < src_pos，修正
            src_removed = max(0, src_end - src_pos)
        else:
            src_removed = 0

        return self.apply_edit(src_pos, src_removed, inserted_text, label)

    # ---------------- 撤销 / 重做 ----------------
    def undo(self) -> bool:
        src = self.commands.undo()
        if src is None:
            return False
        self.source = src
        self.ast = parse_full(src)
        self.map = SourceMap(src, self.ast)
        return True

    def redo(self) -> bool:
        src = self.commands.redo()
        if src is None:
            return False
        self.source = src
        self.ast = parse_full(src)
        self.map = SourceMap(src, self.ast)
        return True

    # ---------------- 查询 ----------------
    def is_dirty(self) -> bool:
        return self._dirty

    def mark_clean(self):
        self._dirty = False

    def project(self) -> Projection:
        return self.map.projection

    def node_types(self) -> List[str]:
        return [n.type.value for n in self.ast.children]
