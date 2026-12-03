# -*- coding: utf-8 -*-
"""AST 数据模型：节点是源码的语义索引，不是数据真相。

对应 C++ 版 src/core/AstNode.h。
每个节点携带稳定 id、类型、源码区间 [start, end)、子节点与元信息。
"""
from __future__ import annotations
from dataclasses import dataclass, field
from enum import Enum
from typing import Dict, List, Optional


class NodeType(str, Enum):
    DOCUMENT = "document"
    TEXT = "text"
    HEADING = "heading"
    EMPHASIS = "emphasis"
    MATH_INLINE = "math_inline"
    MATH_DISPLAY = "math_display"
    ENVIRONMENT = "environment"
    CITE = "cite"
    REF = "ref"
    LABEL = "label"
    COMMENT = "comment"
    CAPTION = "caption"   # 图/表标题（S1）
    ITEM = "item"         # 列表项（S1）
    OPAQUE = "opaque"     # 未知/不支持的 LaTeX 结构，逐字节无损保留
    VERBATIM = "verbatim" # 原样环境（tikzpicture 等），整体视为 opaque


# 云雀：可视化视图可以安全渲染的类型；其余降级为源码片段
RICH_TYPES = {
    NodeType.TEXT, NodeType.HEADING, NodeType.EMPHASIS,
    NodeType.MATH_INLINE, NodeType.MATH_DISPLAY,
    NodeType.CITE, NodeType.REF, NodeType.LABEL, NodeType.COMMENT,
    NodeType.CAPTION, NodeType.ITEM,
}


@dataclass
class AstNode:
    id: str
    type: NodeType
    start: int                      # 源码区间起点（含）
    end: int                        # 源码区间终点（不含）
    children: List["AstNode"] = field(default_factory=list)
    meta: Dict[str, object] = field(default_factory=dict)

    # ---- 查询工具 ----
    def contains(self, offset: int) -> bool:
        return self.start <= offset < self.end

    def descendants(self):
        for c in self.children:
            yield c
            yield from c.descendants()

    def deepest_at(self, offset: int) -> "AstNode":
        """返回包含 offset 的最深节点。"""
        for c in self.children:
            if c.contains(offset):
                return c.deepest_at(offset)
        return self

    def clone_shallow(self) -> "AstNode":
        return AstNode(self.id, self.type, self.start, self.end,
                       list(self.children), dict(self.meta))

    def to_dict(self, source: str) -> dict:
        return {
            "id": self.id,
            "type": self.type.value,
            "range": [self.start, self.end],
            "text": source[self.start:self.end],
            "meta": dict(self.meta),
            "children": [c.to_dict(source) for c in self.children],
        }


class IdFactory:
    """稳定 id 生成器。增量解析时复用未变节点的 id，仅新节点取新 id。"""
    def __init__(self, start: int = 1):
        self._serial = start

    def new(self, node_type: NodeType) -> str:
        s = self._serial
        self._serial += 1
        return f"{node_type.value}-{s}"

    @classmethod
    def from_ast(cls, root: AstNode) -> "IdFactory":
        max_serial = 0
        for n in [root] + list(root.descendants()):
            tail = n.id.rsplit("-", 1)[-1]
            if tail.isdigit():
                max_serial = max(max_serial, int(tail))
        return cls(max_serial + 1)
