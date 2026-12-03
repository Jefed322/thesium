"""Zotero 联动双路径：
1) 主路径：读取 Better BibTeX 自动导出的 .bib（保留稳定 citation key）；
2) 辅路径：只读打开 Zotero SQLite，导入条目（支持 Zotero 6/7 表结构差异）。

只读约束：以 SQLite URI mode=ro 打开，绝不写入用户 Zotero 数据库。
"""
from __future__ import annotations

import sqlite3
from pathlib import Path
from typing import Dict, List, Optional

from bib_model import BibEntry
from bib_parser import parse_bib

# Zotero 字段名 -> BibTeX 字段名
_FIELD_MAP = {
    "title": "title", "date": "year", "publicationTitle": "journal",
    "bookTitle": "booktitle", "volume": "volume", "issue": "number",
    "pages": "pages", "DOI": "doi", "url": "url", "publisher": "publisher",
    "abstractNote": "abstract", "keywords": "keywords", "ISSN": "issn",
    "ISBN": "isbn", "extra": "note", "university": "school",
    "institution": "institution", "place": "address", "edition": "edition",
    "series": "series", "language": "language",
}

_TYPE_MAP = {
    "journalArticle": "article", "book": "book", "bookSection": "incollection",
    "conferencePaper": "inproceedings", "thesis": "phdthesis", "report": "techreport",
    "preprint": "misc", "webpage": "misc", "patent": "misc", "dataset": "misc",
}


def import_bbt_bib(path: Path | str) -> List[BibEntry]:
    """主路径：导入 BBT 导出的 .bib，保留其稳定 key。"""
    result = parse_bib(Path(path).read_text(encoding="utf-8"))
    for entry in result.entries:
        entry.source = "zotero"
        if entry.get("citationkey"):
            entry.extra["bbtKey"] = entry.get("citationkey")
    return result.entries


def _table_exists(conn: sqlite3.Connection, name: str) -> bool:
    row = conn.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name=?", (name,)).fetchone()
    return row is not None


def _creator_names(conn: sqlite3.Connection, item_id: int) -> List[str]:
    """兼容 Zotero 6（creators 表）与 Zotero 7（creatorData 表）。"""
    order_col = "orderIndex"
    try:
        rows = conn.execute(
            f"SELECT c.firstName, c.lastName FROM itemCreators ic "
            f"JOIN creators c ON c.creatorID=ic.creatorID "
            f"WHERE ic.itemID=? ORDER BY ic.{order_col}", (item_id,)
        ).fetchall()
    except sqlite3.Error:
        rows = []
    if not rows and _table_exists(conn, "creatorData"):
        try:
            rows = conn.execute(
                "SELECT cd.firstName, cd.lastName FROM itemCreators ic "
                "JOIN itemCreatorData icd ON icd.itemCreatorID=ic.itemCreatorID "
                "JOIN creatorData cd ON cd.creatorDataID=icd.creatorDataID "
                "WHERE ic.itemID=? ORDER BY ic.orderIndex", (item_id,)
            ).fetchall()
        except sqlite3.Error:
            rows = []
    names = []
    for first, last in rows:
        full = " ".join(x for x in (last or "", first or "") if x).strip()
        # 中文 Zotero 常把全名放 lastName
        if full:
            names.append(full)
    return names


def import_zotero_sqlite(db_path: Path | str, limit: Optional[int] = None) -> List[BibEntry]:
    """辅路径：只读导入 Zotero SQLite。返回 BibEntry 列表。"""
    p = Path(db_path)
    if not p.exists():
        raise FileNotFoundError(f"Zotero 数据库不存在：{p}")
    uri = f"file:{p.as_posix()}?mode=ro"
    conn = sqlite3.connect(uri, uri=True)
    conn.row_factory = sqlite3.Row
    try:
        # 字段表
        field_names: Dict[int, str] = {}
        for row in conn.execute("SELECT fieldID, fieldName FROM fields"):
            field_names[row["fieldID"]] = row["fieldName"]
        type_names: Dict[int, str] = {}
        if _table_exists(conn, "itemTypes"):
            for row in conn.execute("SELECT itemTypeID, typeName FROM itemTypes"):
                type_names[row["itemTypeID"]] = row["typeName"]

        # 收集所有 itemData（含父条目字段合并到子条目，简化处理）
        data: Dict[int, Dict[str, str]] = {}
        for row in conn.execute("SELECT itemID, fieldID, valueID FROM itemData"):
            value_row = conn.execute("SELECT value FROM itemDataValues WHERE valueID=?",
                                     (row["valueID"],)).fetchone()
            if not value_row:
                continue
            fname = field_names.get(row["fieldID"], "")
            if fname:
                data.setdefault(row["itemID"], {})[fname] = value_row["value"]

        query = ("SELECT i.itemID, i.key, i.itemTypeID FROM items i "
                 "WHERE i.itemID NOT IN (SELECT itemID FROM deletedItems) "
                 "ORDER BY i.itemID")
        if limit:
            query += f" LIMIT {int(limit)}"
        entries: List[BibEntry] = []
        for row in conn.execute(query):
            item_id = row["itemID"]
            ztype = type_names.get(row["itemTypeID"], "journalArticle")
            fields = dict(data.get(item_id, {}))
            title = fields.get("title", "")
            if not title:
                continue  # 附件/笔记等无标题项跳过
            bib_fields: Dict[str, str] = {"title": title}
            for zname, bname in _FIELD_MAP.items():
                value = fields.get(zname, "")
                if not value:
                    continue
                if bname == "year":
                    value = value[:4]
                bib_fields[bname] = value
            creators = _creator_names(conn, item_id)
            if creators:
                bib_fields["author"] = " and ".join(creators)
            bib_type = _TYPE_MAP.get(ztype, "misc")
            key = f"zotero{row['key']}"
            entry = BibEntry(type=bib_type, key=key,
                             fields={"type": bib_type, "key": key, **bib_fields},
                             source="zotero", uid=row["key"], library_id="zotero")
            entries.append(entry)
        return entries
    finally:
        conn.close()
