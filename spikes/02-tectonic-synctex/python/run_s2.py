# -*- coding: utf-8 -*-
"""S2 验证运行器：Tectonic 中文编译 + 日志解析 + SyncTeX 正反向搜索。

用法：python3 run_s2.py
前置：tools/tectonic/msvc/tectonic.exe 已就位（首次编译会自动下载宏包）。
"""
from __future__ import annotations
import sys
from pathlib import Path
from compile_service import CompileService, parse_log
from synctex import SyncTexIndex

ROOT = Path(__file__).resolve().parents[3]          # 工作区根
TEC = ROOT / "tools" / "tectonic" / "msvc" / "tectonic.exe"
TEX = Path(__file__).parent / "thesis_s2.tex"
OUT = Path(__file__).parent

checks = []


def check(name, ok, detail=""):
    checks.append((name, bool(ok), detail))
    print(f"  [{'PASS' if ok else 'FAIL'}] {name}" + (f" — {detail}" if detail else ""))


def main():
    print("=" * 60)
    print("S2 技术验证：Tectonic 中文编译 + SyncTeX 正反向搜索")
    print("=" * 60)

    if not TEC.exists():
        print(f"FAIL 找不到 Tectonic：{TEC}")
        sys.exit(1)

    # 1) 编译
    print("\n=== T13 Tectonic 中文编译 ===")
    svc = CompileService(TEC, timeout_sec=600)
    result = svc.compile(TEX, OUT, synctex=True)
    check("中文文档编译成功", result.ok,
          f"耗时 {result.duration_ms}ms, exit errors={len(result.errors)}")
    check("生成 PDF", result.pdf_path and Path(result.pdf_path).stat().st_size > 10000,
          f"{Path(result.pdf_path).stat().st_size if result.pdf_path else 0} bytes")
    check("生成 synctex.gz", result.synctex_path and Path(result.synctex_path).exists())

    if not result.ok:
        print("\n编译日志尾部：")
        print("\n".join(result.log.splitlines()[-15:]))
        sys.exit(1)

    # 2) 日志解析（正常编译应无 error 级）
    print("\n=== T14 编译日志解析 ===")
    errors = parse_log(result.log)
    err_errors = [e for e in errors if e.kind == "error"]
    check("正常编译无 error 级错误", len(err_errors) == 0, f"{len(err_errors)} 个")

    # 构造含错误的日志验证解析能力
    bad_log = "./thesis_s2.tex:15: Undefined control sequence.\nLaTeX Warning: Reference undefined.\n"
    parsed = parse_log(bad_log)
    check("解析 tex 错误定位", len(parsed) == 2 and parsed[0].line == 15,
          f"{[(e.kind, e.line, e.message[:20]) for e in parsed]}")

    # 3) SyncTeX
    print("\n=== T15 SyncTeX 正反向搜索 ===")
    idx = SyncTexIndex.parse_file(result.synctex_path)
    stats = idx.stats()
    check("解析到定位点", stats["total"] > 50, f"{stats}")
    check("覆盖多个源码行", stats["lines"] >= 10, f"{stats['lines']} 行")

    # 正向：源码行 → PDF
    fwd = idx.forward(12)
    check("正向搜索（源码行12 → PDF）", fwd is not None and fwd.line == 12,
          fwd.to_dict() if fwd else None)
    check("PDF 坐标在合理范围", fwd and 0 < fwd.x < 700 and 0 < fwd.y < 900,
          f"x={fwd.x:.1f} y={fwd.y:.1f}" if fwd else "")

    # 反向：PDF 坐标 → 源码行
    bwd = idx.backward(fwd.page, fwd.x, fwd.y) if fwd else None
    check("反向搜索（PDF → 源码行12）", bwd is not None and bwd.line == 12,
          bwd.to_dict() if bwd else None)

    # 往返一致性
    ok = True
    for ln in [11, 12, 16, 20, 24]:
        p = idx.forward(ln)
        if not p:
            ok = False
            continue
        b = idx.backward(p.page, p.x, p.y)
        if not b or b.line != ln:
            ok = False
    check("5 个源码行正反向往返一致", ok)

    # 总结
    total = len(checks)
    passed = sum(1 for _, ok, _ in checks if ok)
    print(f"\n总计 {total} 项检查：{passed} 通过，{total - passed} 失败")
    if passed != total:
        print("\n" + "\033[91mFAIL S2 验证未通过\033[0m")
        sys.exit(1)
    print("\n\033[92mPASS S2 验证通过：中文编译与 SyncTeX 双向定位可用\033[0m")
    sys.exit(0)


if __name__ == "__main__":
    main()
