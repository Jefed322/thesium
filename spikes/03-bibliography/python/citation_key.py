"""citation key 生成：可配置模板、中文拼音转写、冲突后缀、BBT 稳定 key 保留。

模板占位符：
  ${author}       第一作者姓氏（中文转拼音、英文取最后一个词）
  ${author:lower} 小写
  ${author:pinyin}强制拼音转写（中文场景显式写法）
  ${year}         年份（缺失用 nodate）
  ${title:first}  标题首个实词（中文取前两字，英文取首个长词）
  ${type}         条目类型

示例：'${author:lower}${year}' -> zhang2023；冲突 -> zhang2023a / zhang2023b。
"""
from __future__ import annotations

import re
from typing import Dict, Iterable, List, Optional

from bib_model import BibEntry, normalize_text

try:
    from pypinyin import lazy_pinyin, Style
    _HAS_PINYIN = True
except ImportError:  # 降级：无 pypinyin 时中文作者取"作者"占位
    _HAS_PINYIN = False

DEFAULT_TEMPLATE = "${author:lower}${year}"
_CJK_RE = re.compile(r"[\u4e00-\u9fff]")
_SUFFIX_RE = re.compile(r"([a-z]|\d+)$")


def _ascii(value: str) -> str:
    """转写为 ASCII 安全字符（LaTeX cite key 保守策略）。"""
    value = normalize_text(value)
    if _HAS_PINYIN and _CJK_RE.search(value):
        value = "".join(lazy_pinyin(value, style=Style.NORMAL))
    value = re.sub(r"[^a-z0-9]+", "", value.lower())
    return value or "anon"


def first_author_surname(entry: BibEntry, force_pinyin: bool = False) -> str:
    authors = entry.authors
    if not authors:
        return "anon"
    first = authors[0]
    # BibTeX "von Last, Jr, First" 形式
    if "," in first:
        first = first.split(",", 1)[0].strip()
    if _CJK_RE.search(first) or force_pinyin:
        # 中文姓名取姓氏（复姓取前两字，常见单姓取首字），而非整名转写
        cjk = "".join(re.findall(r"[\u4e00-\u9fff]", first))
        if not cjk:
            return _ascii(first)
        compound = {"欧阳", "上官", "司马", "诸葛", "东方", "夏侯", "皇甫", "尉迟", "公孙", "慕容"}
        surname = cjk[:2] if cjk[:2] in compound else cjk[:1]
        return _ascii(surname)
    tokens = re.findall(r"[A-Za-z]+", first)
    return tokens[-1].lower() if tokens else _ascii(first)


def first_title_word(entry: BibEntry) -> str:
    title = normalize_text(entry.title)
    if not title:
        return "untitled"
    if _CJK_RE.search(title):
        cjk = "".join(re.findall(r"[\u4e00-\u9fff]", title))[:2]
        return _ascii(cjk) if cjk else "untitled"
    words = [w for w in re.findall(r"[a-z0-9]+", title) if len(w) >= 3]
    return (words[0] if words else "untitled")


def render_template(entry: BibEntry, template: str = DEFAULT_TEMPLATE) -> str:
    year = entry.year.strip() or "nodate"
    year_digits = re.sub(r"\D", "", year)[:4] or "nodate"
    values: Dict[str, str] = {
        "author": first_author_surname(entry),
        "year": year_digits,
        "title:first": first_title_word(entry),
        "type": entry.type or "misc",
    }

    def repl(match: re.Match) -> str:
        token = match.group(1).strip()
        if token == "author:lower":
            return values["author"].lower()
        if token == "author:pinyin":
            return first_author_surname(entry, force_pinyin=True)
        if token in values:
            return values[token]
        return ""

    out = re.sub(r"\$\{([^}]+)\}", repl, template)
    out = re.sub(r"\s+", "", out)
    out = re.sub(r"[^A-Za-z0-9_-]", "", out)
    return out or "ref"


def make_unique(base: str, used: Iterable[str]) -> str:
    """冲突后缀：a/b/c...z，然后 2/3...。"""
    taken = set(used)
    if base not in taken:
        return base
    for ch in "abcdefghijklmnopqrstuvwxyz":
        cand = base + ch
        if cand not in taken:
            return cand
    i = 2
    while base + str(i) in taken:
        i += 1
    return base + str(i)


def is_bbt_stable_key(key: str) -> bool:
    """启发式识别 Better BibTeX 稳定 key（如 Smith2020Abc / zhang2023PhyRev）。

    真正的判定依赖 BBT 导出时的 `citationKey` 字段或用户配置；这里只做
    "非本工具默认模板产物" 的保守识别，避免覆盖用户既有引用。
    """
    if not key:
        return False
    return bool(re.match(r"^[A-Z][A-Za-z]+\d{4}[A-Za-z]+$", key))


def regenerate_keys(entries: List[BibEntry], template: str = DEFAULT_TEMPLATE,
                    preserve: bool = True) -> Dict[str, str]:
    """为一组条目生成 key，返回 {旧 key: 新 key} 映射。"""
    mapping: Dict[str, str] = {}
    used: set[str] = set()
    for entry in entries:
        if preserve and (is_bbt_stable_key(entry.key) or entry.get("citationkey")):
            new_key = entry.get("citationkey") or entry.key
            mapping[entry.key] = new_key
            used.add(new_key)
            continue
        base = render_template(entry, template)
        new_key = make_unique(base, used)
        mapping[entry.key] = new_key
        used.add(new_key)
    return mapping
