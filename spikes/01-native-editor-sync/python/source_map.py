# -*- coding: utf-8 -*-
"""SourceMap：源码 offset ↔ AST 节点 stableId ↔ 视图位置 三向映射。

对应 C++ 版 src/core/SourceMap.{h,cpp}。
映射以"逐字符锚定"方式建立：视图文本的每个字符都记录它对应的源码 offset；
反过来源码每个 offset 记录最近的可见视图位置（被渲染掉的语法字符锚到邻近可见字符）。

这保证了：
  - 光标从源码切到视图不迷路；
  - 未知/opaque 片段逐字符保留，切换来回源码逐字节不变。
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from ast_model import AstNode, NodeType, RICH_TYPES


@dataclass
class Projection:
    """一次投影的结果：视图文本 + 双向字符映射 + 节点锚点。"""
    view_text: str = ""
    # view_to_source[i] = 视图第 i 个字符对应的源码 offset
    view_to_source: List[int] = field(default_factory=list)
    # source_to_view[j] = 源码 offset j 对应的视图位置（含末尾哨兵）
    source_to_view: List[int] = field(default_factory=list)
    # node_id -> (view_start, view_end, render_kind)
    anchors: Dict[str, Tuple[int, int, str]] = field(default_factory=dict)


# 渲染种类
KIND_TEXT = "text"        # 内容逐字符可见
KIND_PLACEHOLDER = "ph"   # 整体占位显示（cite/ref），编辑进入独立输入
KIND_OPAQUE = "opaque"    # 源码片段原样显示


class SourceMap:
    def __init__(self, source: str, ast: AstNode):
        self.source = source
        self.ast = ast
        self.projection: Projection = Projection()
        self.rebuild()

    # ---------------- 投影 ----------------
    def rebuild(self) -> Projection:
        """依据当前 AST 重建视图文本与双向映射。"""
        p = Projection()
        out: List[str] = []
        v2s: List[int] = []
        # 先把所有 s2v 初始化为 -1 哨兵，表示"语法字符不可见"
        s2v = [-1] * (len(self.source) + 1)
        char_cursor = 0  # 视图字符游标（不是片段数）

        def emit(text: str, src_start: int, kind: str, node_id: str,
                 char_src: Optional[List[int]] = None):
            nonlocal char_cursor
            vs = char_cursor
            out.append(text)
            if char_src is None:
                char_src = list(range(src_start, src_start + len(text)))
            for k, so in enumerate(char_src):
                v2s.append(so)
                if 0 <= so < len(s2v) and s2v[so] == -1:
                    s2v[so] = vs + k
            char_cursor += len(text)
            ve = char_cursor
            p.anchors[node_id] = (vs, ve, kind)

        for node in self.ast.children:
            self._render_node(node, emit, p)

        p.view_text = "".join(out)
        p.view_to_source = v2s
        # 修正未可见源码 offset：前向/后向填充到最近可见位置
        last = 0
        for j in range(len(self.source)):
            if s2v[j] == -1:
                s2v[j] = last
            else:
                last = s2v[j]
        s2v[len(self.source)] = len(p.view_text)
        p.source_to_view = s2v

        self.projection = p
        return p

    def _render_node(self, node: AstNode, emit, p: Projection):
        """按节点类型决定渲染文本与锚定方式。"""
        raw = self.source[node.start:node.end]
        t = node.type

        if t == NodeType.TEXT:
            # 正文逐字符可见
            emit(raw, node.start, KIND_TEXT, node.id,
                 list(range(node.start, node.end)))

        elif t == NodeType.HEADING:
            # 只显示标题内容，命令外壳被"渲染掉"（s2v 锚到内容）
            meta = node.meta
            inner_start = node.start
            # 定位第一个 {
            b = raw.find("{")
            content = raw[b + 1:-1] if b != -1 else raw
            cs = node.start + b + 1 if b != -1 else node.start
            emit(content, cs, KIND_TEXT, node.id,
                 list(range(cs, cs + len(content))))

        elif t == NodeType.EMPHASIS:
            b = raw.find("{")
            content = raw[b + 1:-1] if b != -1 else raw
            cs = node.start + b + 1 if b != -1 else node.start
            emit(content, cs, KIND_TEXT, node.id,
                 list(range(cs, cs + len(content))))

        elif t in (NodeType.MATH_INLINE, NodeType.MATH_DISPLAY):
            # 公式保留定界符显示（便于识别），逐字符锚定
            emit(raw, node.start, KIND_TEXT, node.id,
                 list(range(node.start, node.end)))

        elif t == NodeType.CITE:
            keys = node.meta.get("keys", [])
            label = "[" + ",".join(keys) + "]"
            # 占位显示：所有字符锚到节点起点，整体替换
            emit(label, node.start, KIND_PLACEHOLDER, node.id,
                 [node.start] * len(label))

        elif t == NodeType.REF:
            key = str(node.meta.get("key", ""))
            label = "[↪" + key + "]"
            emit(label, node.start, KIND_PLACEHOLDER, node.id,
                 [node.start] * len(label))

        elif t == NodeType.LABEL:
            key = str(node.meta.get("key", ""))
            label = "⟦" + key + "⟧"
            emit(label, node.start, KIND_PLACEHOLDER, node.id,
                 [node.start] * len(label))

        elif t == NodeType.CAPTION:
            # 图表标题只显示标题内容，命令外壳折叠（S1）
            text = str(node.meta.get("text", ""))
            b = raw.find("{")
            cs = node.start + b + 1 if b != -1 else node.start
            emit(text, cs, KIND_TEXT, node.id,
                 list(range(cs, cs + len(text))))

        elif t == NodeType.ITEM:
            # 列表项标记：显示为项目符号，锚到 \item 起点（占位）
            emit("• ", node.start, KIND_PLACEHOLDER, node.id,
                 [node.start] * 2)

        elif t == NodeType.COMMENT:
            # 注释以占位符显示，内容不逐字可见（但源码保留）
            emit("/*…*/", node.start, KIND_PLACEHOLDER, node.id,
                 [node.start] * 5)

        elif t in (NodeType.OPAQUE, NodeType.VERBATIM):
            # 关键：未知结构原样显示，逐字符锚定 → 无损往返
            emit(raw, node.start, KIND_OPAQUE, node.id,
                 list(range(node.start, node.end)))

        elif t == NodeType.ENVIRONMENT:
            # 环境：先渲染开头 \begin{env}，再递归子节点，最后 \end{env}
            env = str(node.meta.get("env", ""))
            head = "\\begin{" + env + "}"
            emit(head, node.start, KIND_OPAQUE, node.id + ":head",
                 list(range(node.start, node.start + len(head))))
            for c in node.children:
                self._render_node(c, emit, p)
            tail = "\\end{" + env + "}"
            ts = node.end - len(tail)
            emit(tail, ts, KIND_OPAQUE, node.id + ":tail",
                 list(range(ts, node.end)))

        else:  # DOCUMENT 兜底
            emit(raw, node.start, KIND_OPAQUE, node.id,
                 list(range(node.start, node.end)))

    # ---------------- 光标映射 ----------------
    def source_cursor_to_view(self, offset: int) -> int:
        """源码 offset → 视图位置。"""
        p = self.projection
        offset = max(0, min(offset, len(self.source)))
        return p.source_to_view[offset]

    def view_cursor_to_source(self, pos: int) -> int:
        """视图位置 → 源码 offset。"""
        p = self.projection
        pos = max(0, min(pos, len(p.view_to_source)))
        if pos == len(p.view_to_source):
            return len(self.source)
        return p.view_to_source[pos]

    def node_at_source(self, offset: int) -> Optional[AstNode]:
        n = self.ast.deepest_at(offset)
        return n if n is not self.ast else None

    def anchor_of(self, node_id: str):
        return self.projection.anchors.get(node_id)

    def cursor_roundtrip_stable(self, offset: int) -> bool:
        """source→view→source 光标往返是否稳定（可见字符应严格回到原 offset）。"""
        v = self.source_cursor_to_view(offset)
        back = self.view_cursor_to_source(v)
        return back == offset
