# -*- coding: utf-8 -*-
"""受控 LaTeX 子集解析器 + 增量重解析。

设计要点：
1. 只解析"受控子集"，其余一律降级为 OPAQUE 节点，逐字节保留，不做语义猜测。
2. 全量解析用于初始化；增量解析只重解析被编辑影响的区间，其余节点及其 stableId 原样复用。
3. 解析结果以"扁平 + 一层环境容器"组织，足以支撑 S0 的光标映射验证。

对应 C++ 版 src/core/IncrementalParser.{h,cpp}。
"""
from __future__ import annotations
import re
from dataclasses import dataclass
from typing import List, Optional, Tuple

from ast_model import AstNode, IdFactory, NodeType

# 带单个必选参数的章节命令
HEADING_CMDS = {"chapter": 1, "section": 2, "subsection": 3, "subsubsection": 4,
                "paragraph": 5, "subparagraph": 6}
# 带单个必选参数的强调命令
EMPH_CMDS = {"textbf", "emph", "textit", "texttt", "underline", "mathrm"}
# 整体 opaque 环境（内容不解析）
OPAQUE_ENVS = {"tikzpicture", "verbatim", "verbatim*", "lstlisting", "minted"}
# 已知安全环境（内容递归解析）
SAFE_ENVS = {"itemize", "enumerate", "description", "center", "flushleft",
             "flushright", "quote", "quotation", "abstract", "figure", "table",
             "equation", "align", "align*", "gather", "matrix", "pmatrix"}

_CMD_TOKEN = re.compile(r"\\([A-Za-z@]+)")
_BRACE_GROUP = re.compile(r"\{")


@dataclass
class ParseContext:
    source: str
    ids: IdFactory


def _match_braced(source: str, pos: int, end: int) -> Optional[int]:
    """pos 指向 '{'，返回匹配的 '}' 之后的位置；处理嵌套与转义。"""
    if pos >= end or source[pos] != "{":
        return None
    depth = 0
    i = pos
    while i < end:
        ch = source[i]
        if ch == "\\":
            i += 2
            continue
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return None  # 未闭合：交给 opaque 处理


def _match_env(source: str, pos: int, end: int, env: str) -> Optional[int]:
    r"""pos 指向 \begin{env} 之后，返回与之配对的 \end{env} 之后的位置。

    S1 修复：用深度计数处理同名嵌套环境（如 itemize 里嵌套 itemize），
    S0 版本用一次 find 会在内层 \end 处提前闭合，导致区间错配。
    """
    begin_tag = "\\begin{" + env + "}"
    end_tag = "\\end{" + env + "}"
    depth = 1
    i = pos
    while i < end:
        b = source.find(begin_tag, i, end)
        e = source.find(end_tag, i, end)
        if e == -1:
            return None  # 未闭合
        if b != -1 and b < e:
            depth += 1
            i = b + len(begin_tag)
        else:
            depth -= 1
            i = e + len(end_tag)
            if depth == 0:
                return i
    return None


def _make_node(ctx: ParseContext, node_type: NodeType, start: int, end: int,
               meta: dict, children: List[AstNode] = None) -> AstNode:
    return AstNode(ctx.ids.new(node_type), node_type, start, end,
                   children or [], dict(meta))


def parse_full(source: str) -> AstNode:
    """全量解析，返回 DOCUMENT 根节点。"""
    ctx = ParseContext(source, IdFactory())
    children = _parse_range(ctx, 0, len(source))
    return AstNode(ctx.ids.new(NodeType.DOCUMENT), NodeType.DOCUMENT,
                   0, len(source), children, {})


def _parse_range(ctx: ParseContext, start: int, end: int) -> List[AstNode]:
    """解析 [start, end) 区间，返回该区间的顶层节点列表。"""
    s = ctx.source
    nodes: List[AstNode] = []
    i = start
    text_start = start

    def flush_text(upto: int):
        nonlocal text_start
        if upto > text_start:
            nodes.append(_make_node(ctx, NodeType.TEXT, text_start, upto, {}))
        text_start = upto

    while i < end:
        matched_node = None
        matched_end = None

        # 1) 行注释 %...（转义 \% 不算）
        if s[i] == "%" and (i == 0 or s[i - 1] != "\\"):
            j = s.find("\n", i, end)
            matched_end = end if j == -1 else j
            matched_node = _make_node(ctx, NodeType.COMMENT, i, matched_end, {})

        # 2) 显示公式 \[ ... \]
        elif s.startswith("\\[", i):
            j = s.find("\\]", i + 2, end)
            if j != -1:
                matched_end = j + 2
                matched_node = _make_node(
                    ctx, NodeType.MATH_DISPLAY, i, matched_end,
                    {"delimiter": "display"})

        # 3) 行内公式 $...$（转义 \$ 不算）
        elif s[i] == "$" and (i == 0 or s[i - 1] != "\\"):
            j = i + 1
            while j < end:
                if s[j] == "\\":
                    j += 2
                    continue
                if s[j] == "$":
                    break
                j += 1
            if j < end:
                matched_end = j + 1
                matched_node = _make_node(
                    ctx, NodeType.MATH_INLINE, i, matched_end,
                    {"delimiter": "inline"})

        # 4) LaTeX 命令
        elif s[i] == "\\":
            m = _CMD_TOKEN.match(s, i, end)
            if m:
                cmd = m.group(1)
                after = m.end()
                res = _parse_command(ctx, i, after, end, cmd)
                if res is not None:
                    matched_node, matched_end = res

        # 5) 其他字符归入文本
        if matched_node is not None and matched_end is not None and matched_end > i:
            flush_text(i)
            nodes.append(matched_node)
            i = matched_end
            text_start = i
        else:
            i += 1

    flush_text(end)
    return nodes


def _parse_command(ctx: ParseContext, start: int, after: int, end: int,
                   cmd: str) -> Optional[Tuple[AstNode, int]]:
    s = ctx.source

    # \begin{env} ... \end{env}
    if cmd == "begin":
        env_m = re.compile(r"\{([^}]*)\}").match(s, after, end)
        if not env_m:
            return None
        env = env_m.group(1)
        body_start = env_m.end()
        body_end = _match_env(s, body_start, end, env)
        if body_end is None:
            # 环境未闭合 → opaque 到区间末，保证无损
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_env", "env": env}), end
        node_end = body_end
        if env in OPAQUE_ENVS:
            node = _make_node(ctx, NodeType.VERBATIM, start, node_end,
                              {"env": env})
        elif env in SAFE_ENVS:
            kids = _parse_range(ctx, body_start, _match_env(s, body_start, end, env)
                                - len("\\end{" + env + "}"))
            node = _make_node(ctx, NodeType.ENVIRONMENT, start, node_end,
                              {"env": env}, kids)
        else:
            node = _make_node(ctx, NodeType.OPAQUE, start, node_end,
                              {"reason": "unknown_env", "env": env})
        return node, node_end

    # \chapter{...} 等章节命令
    if cmd in HEADING_CMDS:
        b = _skip_opt_args(s, after, end)
        arg_end = _match_braced(s, b, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_heading", "cmd": cmd}), end
        return _make_node(ctx, NodeType.HEADING, start, arg_end,
                          {"cmd": cmd, "level": HEADING_CMDS[cmd]}), arg_end

    # \textbf{...} 等强调命令
    if cmd in EMPH_CMDS:
        b = _skip_opt_args(s, after, end)
        arg_end = _match_braced(s, b, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_emph", "cmd": cmd}), end
        return _make_node(ctx, NodeType.EMPHASIS, start, arg_end,
                          {"cmd": cmd}), arg_end

    # \cite{key1,key2}
    if cmd == "cite":
        b = _skip_opt_args(s, after, end)
        arg_end = _match_braced(s, b, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_cite"}), end
        keys = [k.strip() for k in s[b + 1:arg_end - 1].split(",") if k.strip()]
        return _make_node(ctx, NodeType.CITE, start, arg_end,
                          {"keys": keys}), arg_end

    # \caption[short]{long} — 图表标题（S1）
    if cmd == "caption":
        b = _skip_opt_args(s, after, end)
        arg_end = _match_braced(s, b, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_caption"}), end
        inner = s[b + 1:arg_end - 1]
        return _make_node(ctx, NodeType.CAPTION, start, arg_end,
                          {"text": inner}), arg_end

    # \item[label] text — 列表项；内容交给文本流，item 仅作占位锚点（S1）
    if cmd == "item":
        b = _skip_opt_args(s, after, end)
        label = s[after + 1:b - 1] if b > after else ""
        return _make_node(ctx, NodeType.ITEM, start, b,
                          {"label": label}), b

    # \label{key}
    if cmd == "label":
        arg_end = _match_braced(s, after, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_label"}), end
        return _make_node(ctx, NodeType.LABEL, start, arg_end,
                          {"key": s[after + 1:arg_end - 1]}), arg_end

    # \ref / \eqref / \cref / \Cref
    if cmd in {"ref", "eqref", "cref", "Cref", "autoref"}:
        b = _skip_opt_args(s, after, end)
        arg_end = _match_braced(s, b, end)
        if arg_end is None:
            return _make_node(ctx, NodeType.OPAQUE, start, end,
                              {"reason": "unclosed_ref"}), end
        return _make_node(ctx, NodeType.REF, start, arg_end,
                          {"cmd": cmd, "key": s[b + 1:arg_end - 1]}), arg_end

    # 未知命令 → opaque，尽量吞掉其可选/必选参数，保持逐字节无损
    b = _skip_opt_args(s, after, end)
    node_end = b
    while node_end < end and s[node_end] == "{":
        ae = _match_braced(s, node_end, end)
        if ae is None:
            break
        node_end = ae
    return _make_node(ctx, NodeType.OPAQUE, start, node_end,
                      {"reason": "unknown_cmd", "cmd": cmd}), node_end


def _skip_opt_args(s: str, pos: int, end: int) -> int:
    """跳过 [opt] 参数（cite/ref 可带可选参数）。"""
    i = pos
    while i < end and s[i] == "[":
        j = s.find("]", i + 1, end)
        if j == -1:
            break
        i = j + 1
    return i


def parse_incremental(source: str, old_ast: AstNode,
                      edit_pos: int, removed: int, inserted_len: int) -> AstNode:
    """增量重解析：只重建受编辑影响的顶层节点区间。

    返回新 DOCUMENT 根。未受影响区间直接复用旧节点对象（含 stableId）。
    """
    ids = IdFactory.from_ast(old_ast)
    new_len = len(source)
    shift = inserted_len - removed
    ctx = ParseContext(source, ids)

    # 受影响的源码区间：从 edit_pos 向前扩展到所在节点起点，向后到末尾
    # 为保证正确性，重解析从 edit_pos 所在节点起点延伸到文档末尾（尾部连锁）。
    # 头部未受影响区间保持 stableId。
    anchor = _find_reparse_anchor(old_ast, edit_pos)
    head = [n for n in old_ast.children if n.end <= anchor]
    # 修正头部节点的源码区间不变（编辑点在 anchor 之后，头部不受影响）
    tail_nodes = _parse_range(ctx, anchor, new_len)
    children = head + tail_nodes

    return AstNode(old_ast.id, NodeType.DOCUMENT, 0, new_len, children,
                   dict(old_ast.meta))


def _find_reparse_anchor(ast: AstNode, edit_pos: int) -> int:
    """返回需要重解析的起点：edit_pos 所在顶层节点的起点。"""
    for n in ast.children:
        if n.start <= edit_pos < n.end or edit_pos == n.end:
            return n.start
    # 编辑点在所有节点之后（文档尾部追加）→ 从最后一个节点起点重解析
    if ast.children:
        return ast.children[-1].start
    return 0
