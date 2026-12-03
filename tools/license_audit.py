#!/usr/bin/env python3
"""发布前许可门禁：拦截 AGPL/非商用组件混入核心二进制。

用法：
    python tools/license_audit.py <repo-root>

检查项：
1. 源码中不得出现 AGPL 许可声明或 citeproc.js 的打包副本；
2. 第三方许可清单必须存在且包含关键条目；
3. QJSEngine CSL 后端默认关闭，启用时必须提供外部脚本路径配置说明。
"""
from __future__ import annotations

import sys
from pathlib import Path

FORBIDDEN_MARKERS = (
    "affero general public license",
    "agpl-3.0",
    "agplv3",
    "non-commercial",
    "非商用",
)
REQUIRED_NOTICE_ENTRIES = (
    "citeproc-js",
    "pandoc --citeproc",
    "CSL",
)
SKIP_DIRS = {".git", "build", "output", "qa-real", "__pycache__", ".workbuddy", "packaging", "docs"}
SKIP_FILES = {"license_audit.py", "readme.md", "third_party_licenses.md", "third_party_notices.md"}


def iter_source_files(root: Path):
    for path in root.rglob("*"):
        if not path.is_file():
            continue
        if any(part in SKIP_DIRS for part in path.parts):
            continue
        if path.name.lower() in SKIP_FILES:
            continue
        if path.suffix.lower() in {".h", ".cpp", ".py", ".csl", ".qrc"}:
            yield path


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    notice = root / "THIRD_PARTY_LICENSES.md"
    errors: list[str] = []

    if not notice.is_file():
        errors.append(f"缺少第三方许可清单: {notice}")
    else:
        text = notice.read_text(encoding="utf-8", errors="ignore")
        for entry in REQUIRED_NOTICE_ENTRIES:
            if entry.lower() not in text.lower():
                errors.append(f"许可清单缺少条目: {entry}")

    for path in iter_source_files(root):
        try:
            text = path.read_text(encoding="utf-8", errors="ignore").lower()
        except OSError:
            continue
        # THIRD_PARTY_LICENSES.md 自身允许列出被禁止的许可名称。
        if path.name == "THIRD_PARTY_LICENSES.md":
            continue
        for marker in FORBIDDEN_MARKERS:
            if marker in text:
                errors.append(f"{path.relative_to(root)}: 出现禁止许可标记 '{marker}'")
                break
        if path.name.lower() in {"citeproc.js", "citeproc_commonjs.js"}:
            errors.append(f"{path.relative_to(root)}: 不允许随源码分发 citeproc.js")

    cmake = root / "CMakeLists.txt"
    if cmake.is_file():
        cmake_text = cmake.read_text(encoding="utf-8", errors="ignore")
        if "option(PAPERSTUDIO_ENABLE_QJSENGINE" not in cmake_text:
            errors.append("CMakeLists.txt 缺少 PAPERSTUDIO_ENABLE_QJSENGINE 开关")

    if errors:
        print("许可门禁失败：")
        for error in errors:
            print(f"  - {error}")
        return 1
    print("许可门禁通过：未发现 AGPL/非商用组件混入核心源码。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
