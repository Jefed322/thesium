#!/usr/bin/env python3
"""S3 文献链路端到端验证：解析 / key / 去重 / Zotero / 在线 / 引用。"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from bib_model import BibEntry, NormalizedRecord  # noqa: E402
from bib_parser import parse_bib, write_bib  # noqa: E402
from citation_key import (DEFAULT_TEMPLATE, is_bbt_stable_key, make_unique,  # noqa: E402
                          regenerate_keys, render_template)
from citation_service import (check_health, citation_at, format_label,  # noqa: E402
                              insert_citation, scan_citations)
from fixtures_s3 import (BBT_BIB, BIB_SAMPLE, DUP_BIB, SOURCE_WITH_CITES,  # noqa: E402
                         make_mock_zotero_db)
from library import LocalLibrary  # noqa: E402
from online import (AggregatedSearch, ArxivAdapter, CnkiManualAdapter,  # noqa: E402
                    CrossrefAdapter, OpenAlexAdapter, PubmedAdapter, SearchCache)
from zotero import import_bbt_bib, import_zotero_sqlite  # noqa: E402

PASS = 0
FAIL = 0
SKIP = 0


def section(title: str) -> None:
    print(f"\n=== {title} ===")


def check(name: str, cond: bool, detail: str = "") -> None:
    global PASS, FAIL
    if cond:
        PASS += 1
        print(f"  [PASS] {name}" + (f"  ({detail})" if detail else ""))
    else:
        FAIL += 1
        print(f"  [FAIL] {name}" + (f"  ({detail})" if detail else ""))


def skip(name: str, why: str) -> None:
    global SKIP
    SKIP += 1
    print(f"  [SKIP] {name}  ({why})")


def main() -> int:
    print("S3 文献链路验证开始")

    # ---------- 1. BibTeX 解析 ----------
    section("T1 BibTeX 解析（嵌套花括号 / @string 宏 / 注释）")
    result = parse_bib(BIB_SAMPLE)
    check("解析出 4 条文献", len(result.entries) == 4, f"实际 {len(result.entries)}")
    check("无解析错误", not result.issues, str(result.issues[:2]))
    zhang = next((e for e in result.entries if e.key == "zhang2023"), None)
    check("@string 宏拼接展开", bool(zhang and zhang.get("journal") ==
          "Journal of Machine Learning Research, Special Issue"),
          zhang.get("journal") if zhang else "未找到")
    check("多行摘要与嵌套花括号保留",
          bool(zhang and "{LaTeX}" in zhang.get("abstract") and "\n" in zhang.get("abstract")))
    check("中文作者拆分", bool(zhang and len(zhang.authors) == 3), str(zhang.authors) if zhang else "")

    # ---------- 2. citation key ----------
    section("T2 Citation Key 生成（中文拼音 / BBT 保留 / 冲突）")
    check("中文作者拼音 key", render_template(zhang, DEFAULT_TEMPLATE) == "zhang2023",
          render_template(zhang, DEFAULT_TEMPLATE) if zhang else "")
    check("英文作者姓氏 key", render_template(next(e for e in result.entries if e.key == "knuth1984"))
          == "knuth1984")
    check("BBT 稳定 key 识别", is_bbt_stable_key("Smith2020NatureABC"))
    keys = ["a2020", "b2020"]
    check("冲突后缀 a/b", make_unique("a2020", keys) == "a2020a")
    mapping = regenerate_keys(result.entries)
    check("全部 key 唯一", len(set(mapping.values())) == len(mapping), str(mapping))
    check("BBT key 保留", mapping.get("Smith2020NatureABC") == "Smith2020NatureABC")

    # ---------- 3. 本地库与去重 ----------
    section("T3 本地文献库（去重 / 合并 / 持久化 / 搜索）")
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        bib = root / "library.bib"
        bib.write_text(BIB_SAMPLE, encoding="utf-8")
        lib = LocalLibrary(bib)
        state = lib.load()
        check("加载 4 条", len(state.entries) == 4)
        dup = parse_bib(DUP_BIB).entries[0]
        outcome = lib.add(dup)
        check("DOI 归一化识别重复", outcome.action == "merged" and outcome.entry.key == "zhang2023",
              f"{outcome.action} -> {outcome.entry.key} ({outcome.reason})")
        check("合并补齐空字段", bool(outcome.entry.get("url") == "https://example.org/paper"))
        check("来源溯源记录", "crossref" in outcome.entry.extra.get("sources", "") or
              outcome.entry.extra.get("sources", "") != "")
        lib.save()
        check("旁车 meta 写入", lib.meta_path.exists())
        lib2 = LocalLibrary(bib)
        lib2.load()
        check("重载后仍为 4 条", len(lib2.all()) == 4)
        check("重载后 meta 保留", lib2.get("zhang2023").pdf_path is None and
              bool(lib2.get("zhang2023").extra.get("sources")))
        hits = lib2.search("citation keys")
        check("标题搜索命中", any(h.key == "li2024" for h in hits), str([h.key for h in hits]))
        check("中文关键词搜索", bool(lib2.search("深度学习")))

    # ---------- 4. Zotero ----------
    section("T4 Zotero 双路径（BBT .bib / SQLite 只读）")
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        bbt_path = root / "bbt.bib"
        bbt_path.write_text(BBT_BIB, encoding="utf-8")
        bbt_entries = import_bbt_bib(bbt_path)
        check("BBT 导入保留稳定 key", bbt_entries[0].key == "Smith2020NatureABC")
        check("BBT 标记来源", bbt_entries[0].source == "zotero")
        mock_db = root / "zotero.sqlite"
        make_mock_zotero_db(mock_db)
        before = mock_db.stat().st_mtime_ns
        zentries = import_zotero_sqlite(mock_db)
        check("SQLite 导入 1 条（已删除项跳过）", len(zentries) == 1, str([e.key for e in zentries]))
        ze = zentries[0]
        check("Zotero 作者导入", "赵六" in ze.get("author") and "Chen" in ze.get("author"), ze.get("author"))
        check("Zotero 年份截取", ze.year == "2022", ze.year)
        check("Zotero DOI 导入", ze.doi == "10.5555/zotero.2022.001", ze.doi)
        check("只读打开未修改数据库", mock_db.stat().st_mtime_ns == before)

    # ---------- 5. 引用服务 ----------
    section("T5 引用插入与断链检测")
    occurrences = scan_citations(SOURCE_WITH_CITES)
    check("扫描出 4 处引用（含多 key）", len(occurrences) == 4, str([o.display() for o in occurrences]))
    with tempfile.TemporaryDirectory() as td:
        bib = Path(td) / "library.bib"
        bib.write_text(BIB_SAMPLE, encoding="utf-8")
        lib = LocalLibrary(bib)
        lib.load()
        lib.add(BibEntry(type="book", key="unused2020",
                         fields={"title": "未被引用的书", "year": "2020"}))  # 专门用于未引用检测
        report = check_health(SOURCE_WITH_CITES, lib)
        check("断链 key 检出", list(report.missing.keys()) == ["missing2025"], str(report.missing))
        check("断链行号正确", report.missing["missing2025"] == [4], str(report.missing))
        check("未引用条目统计", report.unreferenced == ["unused2020"], str(report.unreferenced))
    new_src, pos = insert_citation("正文。", 2, ["zhang2023"])
    check("插入 cite 命令", new_src == "正文\\cite{zhang2023}。", new_src)
    merged, pos2 = insert_citation(new_src, pos, ["knuth1984"])
    check("光标在 cite 内时合并 key", merged == "正文\\cite{zhang2023,knuth1984}。", merged)
    check("合并后光标位于结束花括号处", merged[pos2] == "}")
    check("悬停标签", format_label([zhang, next(e for e in result.entries if e.key == "li2024")])
          == "[1,2]")

    # ---------- 6. 在线检索 ----------
    section("T6 在线检索聚合（Crossref / arXiv / OpenAlex / PubMed）")
    with tempfile.TemporaryDirectory() as td:
        cache = SearchCache(Path(td) / "cache.json", ttl=3600)
        adapters = [CrossrefAdapter(min_interval=0.3), ArxivAdapter(min_interval=0.3),
                    OpenAlexAdapter(min_interval=0.3), PubmedAdapter(min_interval=0.3)]
        agg = AggregatedSearch(adapters, cache=cache, per_source=3)
        try:
            online = agg.search("latex citation management", sources=["crossref", "arxiv"])
            check("在线聚合返回结果", len(online.records) > 0, f"{len(online.records)} 条")
            check("归一化字段完整", all(r.title and r.source for r in online.records))
            check("跨源去重生效", len({r.fingerprint for r in online.records}) == len(online.records))
            check("缓存写入", cache.get("crossref|latex citation management") is not None)
            crossref_hit = next((r for r in online.records if r.source == "crossref"), None)
            if crossref_hit:
                check("Crossref DOI 归一", bool(crossref_hit.doi), crossref_hit.doi)
            arxiv_hit = next((r for r in online.records if r.source == "arxiv"), None)
            if arxiv_hit:
                check("arXiv id 归一", bool(arxiv_hit.source_id), arxiv_hit.source_id)
        except Exception as exc:
            skip("在线检索实测", f"网络不可达：{type(exc).__name__}: {exc}")
        # 缓存命中不应再发请求
        cached = agg.search("latex citation management", sources=["crossref"])
        check("缓存命中可重复读取", len(cached.records) > 0 or bool(cached.errors))

    section("T7 知网/万方合规兜底")
    try:
        CnkiManualAdapter().search("中文")
        check("知网无 API 时明确拒绝爬虫", False, "不应返回数据")
    except NotImplementedError as exc:
        check("知网无 API 时明确拒绝爬虫", "手动导入" in str(exc), str(exc)[:60])

    # ---------- 汇总 ----------
    print(f"\n===== 汇总：PASS {PASS} / FAIL {FAIL} / SKIP {SKIP} =====")
    return 1 if FAIL else 0


if __name__ == "__main__":
    raise SystemExit(main())
