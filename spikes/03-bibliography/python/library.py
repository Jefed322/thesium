"""本地文献库：.bib 为真源 + 旁车 meta + DOI/标题指纹去重 + 搜索。"""
from __future__ import annotations

import difflib
import json
import os
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Tuple

from bib_model import BibEntry, normalize_text, title_fingerprint
from bib_parser import ParseResult, parse_bib, write_bib


@dataclass
class AddOutcome:
    entry: BibEntry
    action: str                      # added / merged / duplicate
    matched_key: Optional[str] = None
    reason: str = ""


@dataclass
class LibraryState:
    entries: List[BibEntry] = field(default_factory=list)
    issues: List[str] = field(default_factory=list)


class LocalLibrary:
    def __init__(self, bib_path: Path | str, meta_path: Path | str | None = None):
        self.bib_path = Path(bib_path)
        self.meta_path = Path(meta_path) if meta_path else self.bib_path.with_suffix(".paper-meta.json")
        self._by_key: Dict[str, BibEntry] = {}
        self._by_fingerprint: Dict[str, str] = {}
        self._meta: Dict[str, dict] = {}

    # ---------- 加载 / 保存 ----------
    def load(self) -> LibraryState:
        state = LibraryState()
        if not self.bib_path.exists():
            return state
        result: ParseResult = parse_bib(self.bib_path.read_text(encoding="utf-8"))
        state.issues = [f"L{i.line}: {i.message}" for i in result.issues]
        if self.meta_path.exists():
            try:
                self._meta = json.loads(self.meta_path.read_text(encoding="utf-8")).get("entries", {})
            except (ValueError, OSError):
                state.issues.append("旁车 meta 解析失败，已忽略")
                self._meta = {}
        for entry in result.entries:
            meta = self._meta.get(entry.key, {})
            entry.uid = meta.get("uid")
            entry.source = meta.get("source", "local")
            entry.library_id = meta.get("libraryId")
            entry.pdf_path = meta.get("pdfPath")
            entry.tags = list(meta.get("tags", []))
            entry.extra = dict(meta.get("extra", {}))
            self._index_add(entry)
        state.entries = list(self._by_key.values())
        return state

    def _index_add(self, entry: BibEntry) -> None:
        self._by_key[entry.key] = entry
        fp = entry.fingerprint
        if fp and fp not in self._by_fingerprint:
            self._by_fingerprint[fp] = entry.key

    def save(self) -> None:
        """原子写：临时文件 + 替换，避免中途崩溃损坏 .bib。"""
        self.bib_path.parent.mkdir(parents=True, exist_ok=True)
        payload = write_bib(list(self._by_key.values()))
        fd, tmp = tempfile.mkstemp(prefix=".paper-bib-", suffix=".tmp", dir=self.bib_path.parent)
        try:
            with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
                f.write(payload)
            os.replace(tmp, self.bib_path)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)
        meta = {"version": 1, "entries": {
            e.key: {
                "uid": e.uid, "source": e.source, "libraryId": e.library_id,
                "pdfPath": e.pdf_path, "tags": e.tags, "extra": e.extra,
            } for e in self._by_key.values()
        }}
        self.meta_path.write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")

    # ---------- 去重与合并 ----------
    @staticmethod
    def _similar(a: str, b: str) -> float:
        return difflib.SequenceMatcher(None, normalize_text(a), normalize_text(b)).ratio()

    def find_duplicate(self, entry: BibEntry) -> Tuple[Optional[BibEntry], str]:
        fp = entry.fingerprint
        if fp and fp in self._by_fingerprint:
            return self._by_key.get(self._by_fingerprint[fp]), "fingerprint"
        # 标题高相似 + 同年份作为次级判据
        if entry.year:
            for existing in self._by_key.values():
                if existing.year == entry.year and self._similar(existing.title, entry.title) >= 0.94:
                    return existing, "title-similarity"
        return None, ""

    @staticmethod
    def merge(target: BibEntry, incoming: BibEntry) -> None:
        for k, v in incoming.fields.items():
            if k in ("type", "key"):
                continue
            if not target.fields.get(k) and v:
                target.fields[k] = v
        for tag in incoming.tags:
            if tag not in target.tags:
                target.tags.append(tag)
        sources = target.extra.get("sources", target.source)
        if incoming.source not in sources.split(","):
            sources = sources + "," + incoming.source
        target.extra["sources"] = sources
        if not target.pdf_path and incoming.pdf_path:
            target.pdf_path = incoming.pdf_path

    def add(self, entry: BibEntry, dedup: bool = True) -> AddOutcome:
        dup, reason = self.find_duplicate(entry) if dedup else (None, "")
        if dup is not None:
            self.merge(dup, entry)
            return AddOutcome(dup, "merged", dup.key, reason)
        self._index_add(entry)
        return AddOutcome(entry, "added", None, "new")

    # ---------- 查询 ----------
    def get(self, key: str) -> Optional[BibEntry]:
        return self._by_key.get(key)

    def all(self) -> List[BibEntry]:
        return list(self._by_key.values())

    def search(self, query: str, limit: int = 20, fields: Iterable[str] = ("title", "author", "year", "keywords", "abstract")) -> List[BibEntry]:
        q = normalize_text(query)
        if not q:
            return self.all()[:limit]
        scored: List[Tuple[float, BibEntry]] = []
        for e in self._by_key.values():
            score = 0.0
            for name in fields:
                value = normalize_text(e.get(name))
                if not value:
                    continue
                if value == q:
                    score += 10
                elif q in value:
                    score += 5
                else:
                    score += self._similar(value, q) * 2
            if e.key.lower() == q:
                score += 12
            if score > 0:
                scored.append((score, e))
        scored.sort(key=lambda x: -x[0])
        return [e for _, e in scored[:limit]]
