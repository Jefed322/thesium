"""S3 文献数据模型：BibEntry / NormalizedRecord / 指纹与格式化工具。

设计原则（对应设计方案 §4.1）：
- BibTeX 字段是原文，扩展字段（uid/source/tags/pdfPath...）走旁车 meta，不污染 .bib。
- 指纹用于去重：DOI 优先，其次标题归一化 + 年份。
"""
from __future__ import annotations

import re
import unicodedata
from dataclasses import dataclass, field
from typing import Dict, List, Optional

STANDARD_FIELDS = [
    "type", "key", "author", "title", "journal", "booktitle", "year",
    "volume", "number", "pages", "doi", "url", "publisher", "abstract",
    "keywords", "editor", "school", "institution", "address", "month",
    "note", "issn", "isbn", "language", "series", "edition",
]

# 这些字段在 BibTeX 中常含花括号（保护大写/中文），格式化时需剥离
_BRACE_RE = re.compile(r"[{}]")
_WS_RE = re.compile(r"\s+")


def normalize_text(value: str) -> str:
    """归一化文本：NFKC、去花括号、压缩空白、小写。用于指纹与标题比对。"""
    if not value:
        return ""
    value = unicodedata.normalize("NFKC", value)
    value = _BRACE_RE.sub("", value)
    return _WS_RE.sub(" ", value).strip().lower()


def title_fingerprint(title: str, year: Optional[str] = None) -> str:
    """标题指纹：去标点、归一化后的标题；年份可选参与。"""
    t = normalize_text(title)
    t = re.sub(r"[^\w\u4e00-\u9fff]+", "", t)
    return t + ("|" + str(year) if year else "")


def doi_normalized(doi: str) -> str:
    """DOI 归一化：小写、去 http(s)://doi.org/ 前缀与空白。"""
    if not doi:
        return ""
    d = doi.strip().lower()
    d = re.sub(r"^https?://(dx\.)?doi\.org/", "", d)
    return re.sub(r"\s+", "", d)


@dataclass
class BibEntry:
    """一条文献。fields 保存全部原始 BibTeX 字段（键小写）。"""

    type: str
    key: str
    fields: Dict[str, str] = field(default_factory=dict)
    # 扩展元数据（不写入 .bib，存旁车 .paper-meta.json）
    uid: Optional[str] = None
    source: str = "local"              # local / zotero / arxiv / crossref / openalex / pubmed / cnki-manual
    library_id: Optional[str] = None
    pdf_path: Optional[str] = None
    tags: List[str] = field(default_factory=list)
    extra: Dict[str, str] = field(default_factory=dict)

    def get(self, name: str, default: str = "") -> str:
        v = self.fields.get(name.lower(), "")
        return v if v else default

    @property
    def title(self) -> str:
        return self.get("title")

    @property
    def authors(self) -> List[str]:
        """把 BibTeX author 拆成作者列表（支持 'and' 与中文顿号）。"""
        raw = self.get("author")
        if not raw:
            return []
        parts = re.split(r"\s+and\s+|、|；|;", raw)
        return [p.strip() for p in parts if p.strip()]

    @property
    def year(self) -> str:
        return self.get("year")

    @property
    def doi(self) -> str:
        return doi_normalized(self.get("doi"))

    @property
    def fingerprint(self) -> str:
        if self.doi:
            return "doi:" + self.doi
        return "title:" + title_fingerprint(self.title, self.year)

    def to_bib_field_lines(self, indent: str = "  ") -> List[str]:
        lines = []
        for name, value in self.fields.items():
            if name in ("type", "key"):
                continue
            # 统一用花括号包裹，保留内部大写与中文
            lines.append(f"{indent}{name} = {{{value}}},")
        return lines

    def to_bib(self) -> str:
        lines = [f"@{self.type}{{{self.key},"] + self.to_bib_field_lines() + ["}"]
        return "\n".join(lines)

    def display(self) -> str:
        """悬停卡片用的一行摘要。"""
        first = self.authors[0] if self.authors else "未知作者"
        if len(self.authors) > 1:
            first += " 等"
        bits = [first, self.year, self.title]
        journal = self.get("journal") or self.get("booktitle")
        if journal:
            bits.append(journal)
        return " · ".join(b for b in bits if b)


@dataclass
class NormalizedRecord:
    """在线检索归一化的中间记录（由各 SearchAdapter 产出）。"""

    source: str
    source_id: str
    title: str
    authors: List[str] = field(default_factory=list)
    year: str = ""
    venue: str = ""
    doi: str = ""
    url: str = ""
    abstract: str = ""
    type: str = "article"

    @property
    def fingerprint(self) -> str:
        d = doi_normalized(self.doi)
        return "doi:" + d if d else "title:" + title_fingerprint(self.title, self.year)

    def to_bib_entry(self, key: str) -> BibEntry:
        fields = {
            "title": self.title,
            "author": " and ".join(self.authors),
            "year": self.year,
            "doi": self.doi,
            "url": self.url,
        }
        if self.venue:
            field_name = "journal" if self.type == "article" else "booktitle"
            fields[field_name] = self.venue
        if self.abstract:
            fields["abstract"] = self.abstract
        return BibEntry(
            type=self.type, key=key, fields={k: v for k, v in fields.items() if v},
            source=self.source, uid=self.source_id,
        )
