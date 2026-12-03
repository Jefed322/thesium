"""在线检索聚合：统一 SearchAdapter + 限流 + 文件缓存 + 归一化。

实现源：arXiv / Crossref / PubMed / OpenAlex。
知网/万方：无公开稳定 API，走"手动导入"兜底（CnkiManualAdapter），不做爬虫。
"""
from __future__ import annotations

import json
import threading
import time
import urllib.parse
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional

import requests

from bib_model import NormalizedRecord

UA = "PaperStudio-S3/0.1 (academic editor research; contact: local-test)"


class RateLimiter:
    """按主机名的最小请求间隔（简单节流，非令牌桶）。"""

    def __init__(self, min_interval: float = 1.0):
        self.min_interval = min_interval
        self._last: Dict[str, float] = {}
        self._lock = threading.Lock()

    def wait(self, url: str) -> None:
        host = urllib.parse.urlparse(url).netloc
        with self._lock:
            now = time.monotonic()
            elapsed = now - self._last.get(host, 0.0)
            if elapsed < self.min_interval:
                time.sleep(self.min_interval - elapsed)
            self._last[host] = time.monotonic()


class SearchCache:
    """文件缓存（JSON，TTL 秒）。仅缓存成功响应。"""

    def __init__(self, path: Path | str, ttl: int = 3600):
        self.path = Path(path)
        self.ttl = ttl
        self._data: Dict[str, dict] = {}
        if self.path.exists():
            try:
                self._data = json.loads(self.path.read_text(encoding="utf-8"))
            except ValueError:
                self._data = {}

    def get(self, key: str) -> Optional[list]:
        item = self._data.get(key)
        if not item:
            return None
        if time.time() - item.get("ts", 0) > self.ttl:
            return None
        return item.get("value")

    def put(self, key: str, value: list) -> None:
        self._data[key] = {"ts": time.time(), "value": value}
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.path.write_text(json.dumps(self._data, ensure_ascii=False), encoding="utf-8")


@dataclass
class SearchAdapter:
    name: str
    limiter: RateLimiter = field(default_factory=lambda: RateLimiter(1.0))
    timeout: float = 20.0

    def search(self, query: str, page: int = 1, limit: int = 10) -> List[NormalizedRecord]:
        raise NotImplementedError

    def _get_json(self, url: str, params: dict) -> dict:
        self.limiter.wait(url)
        resp = requests.get(url, params=params, headers={"User-Agent": UA}, timeout=self.timeout)
        resp.raise_for_status()
        return resp.json()

    def _get_text(self, url: str, params: dict) -> str:
        self.limiter.wait(url)
        resp = requests.get(url, params=params, headers={"User-Agent": UA}, timeout=self.timeout)
        resp.raise_for_status()
        return resp.text


class CrossrefAdapter(SearchAdapter):
    def __init__(self, min_interval: float = 1.0, **kwargs):
        super().__init__(name="crossref", limiter=RateLimiter(min_interval), **kwargs)

    def search(self, query, page=1, limit=10):
        data = self._get_json("https://api.crossref.org/works", {
            "query": query, "rows": limit, "offset": (page - 1) * limit,
            "select": "DOI,title,author,published,container-title,type,URL,abstract",
        })
        out = []
        for item in data.get("message", {}).get("items", []):
            title = (item.get("title") or [""])[0]
            if not title:
                continue
            authors = [" ".join(x for x in (a.get("family", ""), a.get("given", "")) if x)
                       for a in item.get("author", [])]
            parts = (item.get("published", {}).get("date-parts") or [[]])[0]
            year = str(parts[0]) if parts else ""
            ctype = item.get("type", "journal-article")
            bib_type = "article" if ctype in ("journal-article", "proceedings-article") else "misc"
            out.append(NormalizedRecord(
                source=self.name, source_id=item.get("DOI", ""), title=title,
                authors=[a for a in authors if a], year=year,
                venue=(item.get("container-title") or [""])[0],
                doi=item.get("DOI", ""), url=item.get("URL", ""),
                abstract=item.get("abstract", ""), type=bib_type,
            ))
        return out


class ArxivAdapter(SearchAdapter):
    def __init__(self, min_interval: float = 1.0, **kwargs):
        super().__init__(name="arxiv", limiter=RateLimiter(min_interval), **kwargs)

    def search(self, query, page=1, limit=10):
        text = self._get_text("https://export.arxiv.org/api/query", {
            "search_query": f"all:{query}", "start": (page - 1) * limit,
            "max_results": limit, "sortBy": "relevance",
        })
        ns = {"a": "http://www.w3.org/2005/Atom"}
        root = ET.fromstring(text)
        out = []
        for entry in root.findall("a:entry", ns):
            title = " ".join((entry.findtext("a:title", default="", namespaces=ns) or "").split())
            if not title:
                continue
            authors = [a.findtext("a:name", default="", namespaces=ns)
                       for a in entry.findall("a:author", ns)]
            published = entry.findtext("a:published", default="", namespaces=ns)
            links = [l.get("href", "") for l in entry.findall("a:link", ns)
                     if l.get("title") == "doi"]
            out.append(NormalizedRecord(
                source=self.name,
                source_id=(entry.findtext("a:id", default="", namespaces=ns) or "").rsplit("/", 1)[-1],
                title=title, authors=[a for a in authors if a],
                year=published[:4], doi=links[0] if links else "",
                url=entry.findtext("a:id", default="", namespaces=ns),
                abstract=" ".join((entry.findtext("a:summary", default="", namespaces=ns) or "").split()),
                type="misc",
            ))
        return out


class OpenAlexAdapter(SearchAdapter):
    def __init__(self, mailto: str = "", min_interval: float = 1.0, **kwargs):
        super().__init__(name="openalex", limiter=RateLimiter(min_interval), **kwargs)
        self.mailto = mailto

    def search(self, query, page=1, limit=10):
        params = {"search": query, "per-page": limit, "page": page}
        if self.mailto:
            params["mailto"] = self.mailto
        data = self._get_json("https://api.openalex.org/works", params)
        out = []
        for item in data.get("results", []):
            title = item.get("title") or item.get("display_name") or ""
            if not title:
                continue
            authors = [a.get("author", {}).get("display_name", "")
                       for a in item.get("authorships", [])]
            doi = (item.get("doi") or "").replace("https://doi.org/", "")
            out.append(NormalizedRecord(
                source=self.name, source_id=item.get("id", "").rsplit("/", 1)[-1],
                title=title, authors=[a for a in authors if a],
                year=str(item.get("publication_year") or ""),
                venue=(item.get("primary_location") or {}).get("source", {}).get("display_name", ""),
                doi=doi, url=item.get("doi") or item.get("id", ""), type="article",
            ))
        return out


class PubmedAdapter(SearchAdapter):
    def __init__(self, min_interval: float = 1.0, **kwargs):
        super().__init__(name="pubmed", limiter=RateLimiter(min_interval), **kwargs)

    def search(self, query, page=1, limit=10):
        base = "https://eutils.ncbi.nlm.nih.gov/entrez/eutils/"
        ids_data = self._get_json(base + "esearch.fcgi", {
            "db": "pubmed", "term": query, "retmax": limit,
            "retstart": (page - 1) * limit, "retmode": "json",
        })
        ids = ids_data.get("esearchresult", {}).get("idlist", [])
        if not ids:
            return []
        summ = self._get_json(base + "esummary.fcgi", {
            "db": "pubmed", "id": ",".join(ids), "retmode": "json",
        })
        out = []
        for uid in ids:
            item = summ.get("result", {}).get(uid, {})
            if not item.get("title"):
                continue
            authors = [a.get("name", "") for a in item.get("authors", [])]
            out.append(NormalizedRecord(
                source=self.name, source_id=uid, title=item["title"],
                authors=[a for a in authors if a],
                year=(item.get("pubdate", "")[:4]),
                venue=item.get("fulljournalname", ""),
                doi=next((x.get("value", "") for x in item.get("articleids", [])
                          if x.get("idtype") == "doi"), ""),
                url=f"https://pubmed.ncbi.nlm.nih.gov/{uid}/", type="article",
            ))
        return out


class CnkiManualAdapter(SearchAdapter):
    """知网/万方：无公开 API，明确不爬虫；仅支持手动导入的 BibTeX/RIS 文件。"""

    def __init__(self, **kwargs):
        super().__init__(name="cnki-manual", **kwargs)

    def search(self, query, page=1, limit=10):
        raise NotImplementedError(
            "知网/万方未提供公开稳定 API；本项目不做爬虫。请用「手动导入 BibTeX/RIS」兜底。"
        )


@dataclass
class AggregatedResult:
    records: List[NormalizedRecord] = field(default_factory=list)
    errors: Dict[str, str] = field(default_factory=dict)


class AggregatedSearch:
    def __init__(self, adapters: List[SearchAdapter], cache: Optional[SearchCache] = None,
                 per_source: int = 5):
        self.adapters = adapters
        self.cache = cache
        self.per_source = per_source

    def search(self, query: str, sources: Optional[List[str]] = None) -> AggregatedResult:
        result = AggregatedResult()
        seen: set[str] = set()
        for adapter in self.adapters:
            if sources and adapter.name not in sources:
                continue
            key = f"{adapter.name}|{query.lower()}"
            records = self.cache.get(key) if self.cache else None
            if records is None:
                try:
                    raw = adapter.search(query, 1, self.per_source)
                    records = [r.__dict__ for r in raw]
                    if self.cache:
                        self.cache.put(key, records)
                except Exception as exc:  # 单源失败不影响聚合
                    result.errors[adapter.name] = f"{type(exc).__name__}: {exc}"
                    continue
            for item in records[:self.per_source]:
                record = NormalizedRecord(**item)
                if record.fingerprint in seen:
                    continue
                seen.add(record.fingerprint)
                result.records.append(record)
        return result
