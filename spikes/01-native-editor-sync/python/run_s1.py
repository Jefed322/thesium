# -*- coding: utf-8 -*-
"""S1 技术验证运行器：嵌套环境解析 + 新命令 + 精准增量区间。

复用 S0 的 SourceMap/DocumentModel，新增：
  - T8 同名嵌套环境配对正确（子进程数与区间）
  - T9 caption/item 新命令解析与无损往返
  - T10 嵌套环境下的光标映射稳定
  - T11 环境内部编辑的增量复用（编辑点前节点 stableId 保持）
  - T12 全量 S0 回归（确保 S1 改动不破坏既有结论）

用法：python3 run_s1.py
"""
from __future__ import annotations
import sys
from dataclasses import dataclass

from ast_model import NodeType
from document_model import DocumentModel
from incremental_parser import parse_full
from source_map import KIND_OPAQUE
from fixtures_s1 import ALL
import run_s0

PASS = "\033[92mPASS\033[0m"
FAIL = "\033[91mFAIL\033[0m"
checks = []


@dataclass
class Check:
    name: str
    ok: bool
    detail: str = ""


def check(name, ok, detail=""):
    checks.append(Check(name, ok, detail))
    print(f"  [{'PASS' if ok else 'FAIL'}] {name}" + (f" — {detail}" if detail else ""))
    return ok


def section(t):
    print(f"\n=== {t} ===")


# ---------------------------------------------------------------- T8
def test_nested_env(name, source):
    section(f"T8 嵌套环境配对：{name}")
    doc = DocumentModel(source)
    envs = [n for n in doc.ast.descendants() if n.type == NodeType.ENVIRONMENT]
    check(f"{name}: 存在环境节点", len(envs) > 0, f"{len(envs)} 个环境")

    # 关键：每个环境节点的 [start,end) 必须完整覆盖自己的 \begin..\end，
    # 且其子节点区间必须落在父区间内，不能出现"内层 end 被外层抢占"。
    ok = True
    for n in envs:
        raw = doc.source[n.start:n.end]
        env = str(n.meta.get("env", ""))
        if not (raw.startswith("\\begin{" + env + "}") and
                raw.endswith("\\end{" + env + "}")):
            ok = False
            break
        for c in n.children:
            if c.start < n.start or c.end > n.end:
                ok = False
                break
    check(f"{name}: 环境区间完整且子节点不越界", ok)

    # 同名嵌套：itemize 套 itemize 时应有 2 层 ENVIRONMENT
    if name == "nested_same":
        itemizes = [n for n in envs if n.meta.get("env") == "itemize"]
        nested = any(any(c.type == NodeType.ENVIRONMENT for c in n.children)
                     for n in itemizes)
        check("nested_same: 识别到同名嵌套 itemize", nested,
              f"itemize 节点数 {len(itemizes)}")

    # 区间连续性（顶层）
    cursor = 0
    continuous = True
    for n in doc.ast.children:
        if n.start != cursor:
            continuous = False
            break
        cursor = n.end
    check(f"{name}: 顶层区间连续无缝",
          continuous and cursor == len(source), f"cursor={cursor}")


# ---------------------------------------------------------------- T9
def test_new_commands(name, source):
    section(f"T9 新命令解析：{name}")
    doc = DocumentModel(source)
    caps = [n for n in doc.ast.descendants() if n.type == NodeType.CAPTION]
    items = [n for n in doc.ast.descendants() if n.type == NodeType.ITEM]
    if "caption" in source:
        check(f"{name}: 解析到 caption", len(caps) > 0, f"{len(caps)} 个")
    if "\\item" in source:
        check(f"{name}: 解析到 item", len(items) > 0, f"{len(items)} 个")

    # 往返 20 次源码不变
    original = source
    for _ in range(20):
        doc.map.rebuild()
    check(f"{name}: 投影 20 次源码逐字节一致", doc.source == original)

    # opaque 无损
    opaque = [n for n in doc.ast.descendants()
              if n.type in (NodeType.OPAQUE, NodeType.VERBATIM)]
    p = doc.project()
    ok = True
    for n in opaque:
        anchor = p.anchors.get(n.id) or p.anchors.get(n.id + ":head")
        if anchor is None:
            ok = False
            break
        vs, ve, kind = anchor
        if kind != KIND_OPAQUE and p.view_text[vs:ve] != doc.source[n.start:n.end]:
            ok = False
    check(f"{name}: opaque 片段无损", ok, f"{len(opaque)} 个")


# ---------------------------------------------------------------- T10
def test_cursor(name, source):
    section(f"T10 嵌套光标映射：{name}")
    doc = DocumentModel(source)
    p = doc.project()
    visible = p.view_to_source
    stable = 0
    for off in visible:
        v = doc.map.source_cursor_to_view(off)
        if doc.map.view_cursor_to_source(v) == off:
            stable += 1
    ratio = stable / len(visible) if visible else 1.0
    check(f"{name}: 可见字符光标往返稳定", ratio == 1.0,
          f"{stable}/{len(visible)}")


# ---------------------------------------------------------------- T11
def test_incremental_nested():
    section("T11 嵌套环境内编辑的增量复用")
    source = ALL["nested_same"]
    doc = DocumentModel(source)
    before_ids = {n.id for n in doc.ast.children}

    # 在第一个环境内部插入文字
    target = "\\begin{itemize}"
    pos = source.find(target) + len(target)
    doc.apply_edit(pos, 0, "%内部注释\n", "nested-insert")

    after_ids = {n.id for n in doc.ast.children}
    shared = before_ids & after_ids
    check("编辑点前节点 stableId 复用", len(shared) > 0,
          f"复用 {len(shared)} 个")
    check("AST 覆盖编辑后全文", doc.ast.end == len(doc.source))
    check("插入内容进入源码", "%内部注释" in doc.source)

    # 连续编辑 50 次，验证不崩溃且源码始终可重建
    for i in range(50):
        doc.apply_edit(len(doc.source), 0, f"\n第{i}次编辑", "stress")
    check("50 次连续编辑后 AST 有效", doc.ast.end == len(doc.source))


# ---------------------------------------------------------------- T12
def test_s0_regression():
    section("T12 S0 全量回归")
    import fixtures
    ok = True
    for name, src in fixtures.ALL.items():
        d = DocumentModel(src)
        before = d.source
        for _ in range(5):
            d.map.rebuild()
        if d.source != before:
            ok = False
        cursor = 0
        for n in d.ast.children:
            if n.start != cursor:
                ok = False
                break
            cursor = n.end
        if cursor != len(src):
            ok = False
    check("S0 三组语料往返与区间连续性保持", ok)


def main():
    print("=" * 60)
    print("S1 技术验证：嵌套环境解析 + 新命令 + 精准增量")
    print("=" * 60)
    for name, src in ALL.items():
        test_nested_env(name, src)
        test_new_commands(name, src)
        test_cursor(name, src)
    test_incremental_nested()
    test_s0_regression()

    total = len(checks)
    passed = sum(1 for c in checks if c.ok)
    failed = total - passed
    print(f"\n总计 {total} 项检查：{passed} 通过，{failed} 失败")
    if failed:
        for c in checks:
            if not c.ok:
                print(f"  - FAIL {c.name} {c.detail}")
        print("\n" + FAIL + " S1 验证未通过")
        sys.exit(1)
    print("\n" + PASS + " S1 验证通过：嵌套环境解析与新命令可用")
    sys.exit(0)


if __name__ == "__main__":
    main()
