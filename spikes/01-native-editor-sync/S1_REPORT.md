# S1 技术验证报告：嵌套环境解析与新命令

- 日期：2026-11-28
- 状态：**通过（Python 26/26；C++ 4/4 全量测试通过，含 S1）**
- 环境：Python 3.13 + Qt 6.8.3 / MinGW 13.1（本机已搭建）

## 结论

S1 修复了 S0 原型中一个真实缺陷：同名嵌套环境（如 `itemize` 套 `itemize`）会被单次 `find \end{}` 提前闭合，导致区间错配。改为深度计数配对后，嵌套环境解析正确，且新增 caption/item 常用命令，增量编辑在嵌套场景下保持稳定。

## 关键改动

1. **嵌套环境配对**：`_match_env` / `matchEnv` 从"一次 find"改为"深度计数"，遇同名 `\begin` 深度 +1、遇 `\end` 深度 -1，归零才闭合。
2. **新节点类型**：`NodeType::Caption`（`\caption[短]{长}`）、`NodeType::Item`（`\item[标签]`）加入 AST、SourceMap 渲染与 RICH_TYPES。
3. **SourceMap 渲染**：caption 只显示标题内容（外壳折叠）；item 显示项目符号占位。
4. **C++ 同步**：上述改动全部移植到 `src/core/`，并新增 `tests/unit/test_s1.cpp`。

## 验证项（Python run_s1.py，26/26）

| 类别 | 内容 | 结果 |
|---|---|---|
| T8 嵌套配对 | 同名嵌套 itemize 识别为 2 层环境；子节点不越界；顶层区间连续 | PASS |
| T9 新命令 | caption/item 正确解析；投影 20 次源码逐字节一致；opaque 无损 | PASS |
| T10 光标映射 | 3 组嵌套/符号语料可见字符往返 100% 稳定 | PASS |
| T11 增量稳定 | 环境内编辑复用前序 stableId；50 次连续编辑 AST 有效 | PASS |
| T12 回归 | S0 三组语料往返与区间连续性保持 | PASS |

## C++ 编译验证（真实 Qt 环境）

本机搭建 Qt 6.8.3 + MinGW 13.1 + Ninja 工具链后，`paper_core` / `paper_editor` / `paper_compile` / `paper_preview` / `PaperStudio` 全部编译通过；`ctest` 4/4 通过（sourcemap / roundtrip / s1 / s2）。

编译过程中修复的真实 C++ 缺陷（此前无 Qt 无法暴露）：
- `AstNode.h` 缺 `<QVariant>`：QVariant 不完整导致 QMap 静态断言失败；
- `SourceMap::emit` 与 Qt 的 `emit` 宏冲突：重命名为 `emitText`；
- `DocumentModel` 构造时以空 AST 构造 SourceMap：空指针解引用段错误，已加防御；
- `SourceEditor` 友元与 `qreal::toInt()` 误用；
- Qt6 移除 `QTextStream::setCodec`：删除遗留调用。

## 复现

```bash
python3 spikes/01-native-editor-sync/python/run_s1.py
ctest --test-dir build --output-on-failure   # 需 Qt 6.8.3 + MinGW 在 PATH
```
