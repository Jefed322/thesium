"""S3 测试语料：覆盖中文作者、BBT key、DOI 重复、宏拼接、Zotero mock 库。"""
from __future__ import annotations

import sqlite3
from pathlib import Path

BIB_SAMPLE = r"""% PaperStudio S3 测试文献库
@string{jmlr = "Journal of Machine Learning Research"}

@comment{这是一条注释}

@article{zhang2023,
  author  = {张三 and 李四 and Wang, Wei},
  title   = {{Deep Learning} for Chinese {NLP}},
  journal = jmlr # {, Special Issue},
  year    = {2023},
  volume  = {24},
  pages   = {1--20},
  doi     = {10.1234/jmlr.2023.001},
  abstract = {这是一段多行摘要，
    包含中文与 {LaTeX} 保护的大写。},
  keywords = {深度学习, 中文}
}

@article{Smith2020NatureABC,
  author = {Smith, John A. and Doe, Jane},
  title = {A Seminal Paper on Graphs},
  journal = {Nature},
  year = {2020},
  doi = {10.1038/s41586-020-0001-9}
}

@inproceedings{li2024,
  author = {王五 and Zhexin, Li},
  title = {Conference Paper on Citation Keys},
  booktitle = "Proceedings of ACL",
  year = "2024",
  pages = {100--110}
}

@book{knuth1984,
  author = {Knuth, Donald E.},
  title = {The TeXbook},
  publisher = {Addison-Wesley},
  year = {1984}
}
"""

# 与 zhang2023 同 DOI、不同 key，用于去重测试
DUP_BIB = r"""@article{duplicate2024,
  author = {Zhang, San and Li, Si},
  title = {Deep Learning for Chinese NLP},
  journal = {Another Journal},
  year = {2024},
  doi = {https://doi.org/10.1234/jmlr.2023.001},
  url = {https://example.org/paper}
}
"""

SOURCE_WITH_CITES = r"""\chapter{引言}

已有研究表明 \cite{zhang2023} 该方法有效，后续工作 \citep{li2024,Smith2020NatureABC} 做了扩展。
本节还需要引用 \cite{missing2025} 与 \cite{zhang2023,knuth1984}。

\bibliographystyle{gb7714}
\bibliography{library}
"""

BBT_BIB = r"""% Better BibTeX 自动导出
@article{Smith2020NatureABC,
  author = {Smith, John A. and Doe, Jane},
  title = {A Seminal Paper on Graphs},
  journal = {Nature},
  year = {2020},
  doi = {10.1038/s41586-020-0001-9},
  citationkey = {Smith2020NatureABC}
}
"""


def make_mock_zotero_db(path: Path) -> None:
    """生成最小 Zotero 6 风格 SQLite 数据库（只读导入测试用）。"""
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        path.unlink()
    conn = sqlite3.connect(path)
    conn.executescript("""
    CREATE TABLE fields (fieldID INTEGER PRIMARY KEY, fieldName TEXT);
    CREATE TABLE itemTypes (itemTypeID INTEGER PRIMARY KEY, typeName TEXT);
    CREATE TABLE itemDataValues (valueID INTEGER PRIMARY KEY, value TEXT);
    CREATE TABLE items (itemID INTEGER PRIMARY KEY, key TEXT, itemTypeID INTEGER, libraryID INTEGER);
    CREATE TABLE deletedItems (itemID INTEGER);
    CREATE TABLE itemData (itemID INTEGER, fieldID INTEGER, valueID INTEGER);
    CREATE TABLE creators (creatorID INTEGER PRIMARY KEY, firstName TEXT, lastName TEXT);
    CREATE TABLE itemCreators (itemID INTEGER, creatorID INTEGER, creatorTypeID INTEGER, orderIndex INTEGER);
    """)
    fields = {
        1: "title", 2: "date", 3: "publicationTitle", 4: "DOI",
        5: "abstractNote", 6: "url", 7: "bookTitle",
    }
    conn.executemany("INSERT INTO fields VALUES (?,?)", list(fields.items()))
    conn.execute("INSERT INTO itemTypes VALUES (1,'journalArticle')")
    conn.execute("INSERT INTO itemTypes VALUES (2,'book')")
    conn.execute("INSERT INTO items VALUES (1,'ZOTKEY123',1,1)")
    conn.execute("INSERT INTO items VALUES (2,'ZOTKEY456',2,1)")
    conn.execute("INSERT INTO deletedItems VALUES (2)")
    values = [
        (1, "Zotero 中文文献测试"), (2, "2022-05-01"), (3, "计算机学报"),
        (4, "10.5555/zotero.2022.001"), (5, "摘要内容"), (6, "https://example.org/z"),
        (7, "Deleted Item"),
    ]
    conn.executemany("INSERT INTO itemDataValues VALUES (?,?)", values)
    data = [(1, 1, 1), (1, 2, 2), (1, 3, 3), (1, 4, 4), (1, 5, 5), (1, 6, 6), (2, 7, 7)]
    conn.executemany("INSERT INTO itemData VALUES (?,?,?)", data)
    conn.execute("INSERT INTO creators VALUES (1,'','赵六')")
    conn.execute("INSERT INTO creators VALUES (2,'Wei','Chen')")
    conn.executemany("INSERT INTO itemCreators VALUES (?,?,?,?)", [(1, 1, 8, 0), (1, 2, 8, 1)])
    conn.commit()
    conn.close()
