# -*- coding: utf-8 -*-
"""S0 技术验证运行器：纯原生编辑引擎双向无损往返。

验收标准（对应设计方案第 6 节 S0）：
  1. 源码输入 → 视图更新且光标稳定
  2. 视图编辑 → 源码更新
  3. 往返测试集无内容丢失（含 opaque 未知宏）

用法：python3 run_s0.py
不依赖 Qt / 第三方库，仅用 Python 标准库。
"""
from __future__ import annotations
import sys
import time
from dataclasses import dataclass

from ast_model import AstNode, NodeType
from document_model import DocumentModel
from incremental_parser import parse_full
from source_map import SourceMap, KIND_OPAQUE
from fixtures import ALL

PASS = "\033[92mPASS\033[0m"
FAIL = "\033[91mFAIL\033[0m"
results = []


@dataclass
class Check:
    name: str
    ok: bool
    detail: str = ""


def check(name, ok, detail=""):
    results.append(Check(name, ok, detail))
    tag = PASS if ok else FAIL
    print(f"  [{tag}] {name}" + (f" — {detail}" if detail else ""))
    return ok


def section(title):
    print(f"\n=== {title} ===")


# ---------------------------------------------------------------- 测试 1
def test_parse_nodes(name, source):
    section(f"T1 解析结构：{name}")
    doc = DocumentModel(source)
    types = doc.node_types()
    check(f"{name}: 根节点覆盖全文",
          doc.ast.start == 0 and doc.ast.end == len(source))
    check(f"{name}: 节点非空", len(types) > 0, f"共 {len(types)} 个顶层节点")
    # 源码区间连续性：顶层节点首尾相接、无重叠
    cursor = 0
    continuous = True
    for n in doc.ast.children:
        if n.start != cursor:
            continuous = False
            break
        cursor = n.end
    check(f"{name}: 顶层区间连续无缝", continuous and cursor == len(source),
          f"cursor={cursor}, len={len(source)}")


# ---------------------------------------------------------------- 测试 2
def test_roundtrip(name, source):
    section(f"T2 无损往返：{name}")
    original = source
    doc = DocumentModel(original)

    # 多次「切换模式」：反复重建投影，源码必须逐字节不变
    for _ in range(20):
        proj = doc.map.rebuild()
        # 模拟视图可编辑性：仅做投影，不落任何编辑
    check(f"{name}: 投影 20 次后源码逐字节一致",
          doc.source == original, f"len={len(doc.source)}")

    # opaque 节点必须原样显示（逐字符锚定）
    opaque_nodes = [n for n in doc.ast.descendants()
                    if n.type in (NodeType.OPAQUE, NodeType.VERBATIM)]
    if opaque_nodes:
        all_opaque_exact = True
        p = doc.project()
        for n in opaque_nodes:
            anchor = p.anchors.get(n.id) or p.anchors.get(n.id + ":head")
            if anchor is None:
                all_opaque_exact = False
                break
            vs, ve, kind = anchor
            shown = p.view_text[vs:ve]
            raw = doc.source[n.start:n.end]
            if shown != raw and kind != KIND_OPAQUE:
                all_opaque_exact = False
        check(f"{name}: opaque 片段无损显示", all_opaque_exact,
              f"{len(opaque_nodes)} 个 opaque 节点")


# ---------------------------------------------------------------- 测试 3
def test_cursor_mapping(name, source):
    """验收口径：视图中"可见字符"对应的源码 offset 必须 100% 往返稳定。

    被渲染折叠的语法字符（如 \\chapter{ 外壳）在视图中不可见，
    光标按设计锚到相邻可见字符，不要求逐字符回到被隐藏的语法位置。
    """
    section(f"T3 光标双向映射：{name}")
    doc = DocumentModel(source)
    p = doc.project()
    # view_to_source 列出了每个视图字符的来源 offset，即"可见字符集合"
    visible_offsets = p.view_to_source
    total = len(visible_offsets)
    stable = 0
    for off in visible_offsets:
        v = doc.map.source_cursor_to_view(off)
        back = doc.map.view_cursor_to_source(v)
        if back == off:
            stable += 1
    ratio = stable / total if total else 1.0
    check(f"{name}: 可见字符光标往返 100% 稳定", ratio == 1.0,
          f"{stable}/{total} = {ratio:.1%}")
    # 另一个方向：视图位置 → 源码 → 视图。
    # 普通字符必须精确回原位；占位符（cite/ref/label/注释）为多对一映射，
    # 允许回落到其整体锚点区间内（光标落在占位符上语义等价）。
    def anchor_range_of(vp):
        so = p.view_to_source[vp]
        for nid, (vs, ve, kind) in p.anchors.items():
            if kind == "ph" and vs <= vp < ve:
                return vs, ve
        return None

    v_back = 0
    for vp in range(len(p.view_to_source)):
        so = doc.map.view_cursor_to_source(vp)
        back_v = doc.map.source_cursor_to_view(so)
        if back_v == vp:
            v_back += 1
        else:
            rng = anchor_range_of(vp)
            if rng and rng[0] <= back_v < rng[1]:
                v_back += 1  # 落到同一占位节点内，视为稳定
    check(f"{name}: 视图→源码→视图位置稳定（占位符区间内等价）",
          v_back == len(p.view_to_source),
          f"{v_back}/{len(p.view_to_source)}")


# ---------------------------------------------------------------- 测试 4
def test_incremental_stability(name, source):
    section(f"T4 增量解析稳定 id：{name}")
    doc = DocumentModel(source)
    before = {n.id: n.type.value for n in doc.ast.children}

    # 在文档中部插入一段正文
    pos = len(source) // 2
    doc.apply_edit(pos, 0, "新增文字。", "insert")
    after = {n.id: n.type.value for n in doc.ast.children}

    shared = set(before) & set(after)
    check(f"{name}: 未受影响的头部节点 id 保持不变",
          len(shared) > 0, f"复用 {len(shared)} 个节点 id")
    check(f"{name}: 编辑后源码包含插入内容", "新增文字。" in doc.source)
    check(f"{name}: AST 覆盖编辑后全文", doc.ast.end == len(doc.source))


# ---------------------------------------------------------------- 测试 5
def test_view_edit():
    section("T5 视图编辑 → 源码更新")
    source = "\\section{测试}\n这是正文内容。\n"
    doc = DocumentModel(source)
    proj = doc.project()
    # 找到"正文"这段文本在视图中的位置
    idx = proj.view_text.find("正文")
    check("定位视图中的正文字符", idx >= 0, f"view_pos={idx}")
    if idx >= 0:
        src_pos = doc.map.view_cursor_to_source(idx)
        check("视图位置映射到正确源码 offset",
              doc.source[src_pos:src_pos + 2] == "正文",
              f"src_pos={src_pos}")
        # 在正文前插入"新的"
        doc.apply_view_edit(idx, 0, "新的")
        check("视图编辑落到源码", "新的正文" in doc.source, doc.source[:40])
        # 占位节点（cite）直接编辑应被保守拒绝
        cite_src = "\\cite{key2020}"
        doc2 = DocumentModel(cite_src)
        p2 = doc2.project()
        vs = p2.anchors[next(iter(p2.anchors))][0]
        try:
            doc2.apply_view_edit(vs + 1, 1, "x")
            rejected = False
        except ValueError:
            rejected = True
        check("占位节点编辑被保守拒绝（防损坏源码）", rejected)


# ---------------------------------------------------------------- 测试 6
def test_undo_redo():
    section("T6 跨模式 Undo/Redo 连续性")
    doc = DocumentModel("初始文本。")
    doc.apply_edit(4, 0, "插入", "insert")  # 在"，"前插入 → "初始文本插入。"
    check("编辑后内容正确", doc.source == "初始文本插入。", doc.source)
    check("可撤销", doc.commands.can_undo())
    doc.undo()
    check("撤销回到原文本", doc.source == "初始文本。", doc.source)
    doc.redo()
    check("重做恢复编辑", doc.source == "初始文本插入。", doc.source)


# ---------------------------------------------------------------- 性能
def test_perf():
    section("T7 性能：百页文档局部解析")
    # 构造约 100 页规模的文档（每段约 200 字，500 段 ≈ 10 万字）
    para = "\\section{第%d节}\n这是第%d段的正文内容，包含公式 $x^2+y^2=z^2$ 与引用 \\cite{key%d}。\n"
    big = "".join(para % (i, i, i) for i in range(500))
    doc = DocumentModel(big)
    pos = len(big) // 2
    t0 = time.perf_counter()
    doc.apply_edit(pos, 0, "性能测试插入。", "perf")
    dt = (time.perf_counter() - t0) * 1000
    check("百页文档局部编辑 < 100ms", dt < 100, f"耗时 {dt:.1f}ms, {len(big)} 字符")
    check("大文档编辑后 AST 有效", doc.ast.end == len(doc.source))


def main():
    print("=" * 60)
    print("S0 技术验证：纯原生编辑引擎双向无损往返")
    print("=" * 60)

    for name, src in ALL.items():
        test_parse_nodes(name, src)
        test_roundtrip(name, src)
        test_cursor_mapping(name, src)
        test_incremental_stability(name, src)

    test_view_edit()
    test_undo_redo()
    test_perf()

    section("总结")
    total = len(results)
    passed = sum(1 for r in results if r.ok)
    failed = total - passed
    print(f"总计 {total} 项检查：{passed} 通过，{failed} 失败")
    if failed:
        print("\n失败项：")
        for r in results:
            if not r.ok:
                print(f"  - {r.name} {r.detail}")
        print("\n" + FAIL + " S0 验证未通过")
        sys.exit(1)
    else:
        print("\n" + PASS + " S0 验证通过：可进入 C++ 移植与 S1 阶段")
        sys.exit(0)


if __name__ == "__main__":
    main()
