# PaperStudio v2.0 · 可视化节点编辑交付报告

日期：2026-11-28
版本：2.0.0

## 1. 目标与边界

v2.0 只做一件事：在**不破坏“源码唯一真相”**的前提下，让可视化视图从只读渲染升级为**受控节点编辑**。

明确不做：

- 不引入富文本自由编辑（QTextDocument 直接改写会破坏 opaque 片段与 `\cite` 占位）。
- 不改变 S0 确立的无损往返语义；所有可视化操作最终仍翻译为源码区间替换。
- 不开放未知命令、`tikzpicture` 等 opaque/verbatim 内容的图形化编辑。

> 后续修订（v5.4.0）：opaque/verbatim 已支持在专用「原始 LaTeX」面板中受控编辑，仍保持源码唯一真相与单步撤销；本节其余 v2.0 设计边界不变。

## 2. 设计与实现

### 2.1 节点编辑编译器 `src/core/NodeEditor.{h,cpp}`

新增纯逻辑层，不持有状态，把可视化操作编译为 `NodeEdit`（源码 `pos / removed / inserted`）：

| 能力 | 节点 | 说明 |
|---|---|---|
| 文本编辑 | Text / Heading / Emphasis / Caption / Math | 只替换命令参数内部，命令外壳逐字节保留；未转义的 `}` 自动转义为 `\}` |
| 属性编辑 | Heading / Emphasis / Environment / Cite / Ref / Label / Item | 标题级别、强调样式、环境名（`\begin`/`\end` 同步改）、citation keys、标签 key、列表项标签 |
| 插入节点 | 任意节点 | 在其后插入 `\section` / `\subsection` / `\textbf` / 普通段落，自动处理重复换行 |
| 拒绝编辑 | Opaque / Verbatim / Comment / Document | 返回明确原因，UI 给出状态提示 |

`applyEdits()` 先按位置升序挑选互不重叠的指令（靠前优先），再降序应用，保证一次提交、一步可撤销。

### 2.2 节点定位

- `SourceMap::nodeById()`：按 stableId 递归定位节点。
- `VisualEditor` 维护**视图位置 ↔ 投影位置**映射：对象占位在视图中占 1 字符，而投影中占一个区间；双击、F2、右键菜单均先经该映射定位，再交给 `nodeById()`。
- `highlightNode()` 用 `QTextEdit::ExtraSelection` 高亮当前节点，浅蓝底。

### 2.3 交互

- **双击节点 / F2**：弹出 `NodeEditDialog`，可编辑文本与属性，实时预览源码变更。
- **右键节点**：`编辑节点…` / `在此节点后插入…` / `复制源码片段`。
- 对话框确认后：一次 `replaceAll` 提交 → 源码视图静默同步 → 可视化重渲染 → 重新做引用健康检查 → 状态栏显示“可撤销”。
- 不可编辑节点双击时只发状态提示，不发编辑信号。

## 3. 本轮修复的问题

1. **双击选区偏移**：`QTextBrowser::mouseDoubleClickEvent` 会选中单词并移动 `textCursor`，导致定位到相邻 Text 节点；改为用 `cursorForPosition(e->position())` 的点击位置定位。
2. **多指令应用顺序**：`applyEdits` 过滤后排序了 `accepted`，但应用循环仍遍历旧数组，导致环境改名的 `\end{}` 被误判为重叠而跳过；已统一遍历 `accepted`。
3. **重叠策略**：改为“靠前指令优先、靠后重叠跳过”，避免靠后指令悄悄覆盖靠前指令。
4. **插入重复换行**：插入点后已有 `\n` 时只补前置换行，不再追加末尾换行。
5. **Qt 6 弃用 API**：`QVariant::type()` → `typeId()`，`QMouseEvent::globalPos()` → `globalPosition()`。

## 4. 验证

- 全量构建通过（Qt 6.8.3 + MinGW 13.1 + Ninja）。
- `ctest` **9/9 通过**（新增 `v2`：10 项编译器/模型用例；`v2_gui`：3 项真实 Widget 交互用例）。
- GUI 自动化用例覆盖：
  - 双击标题节点 → 发出 `editRequested(nodeId)` → 对话框改文本 + 改级别 → 源码变为 `\subsection{新绪论}` → 撤销恢复原文。
  - 双击 opaque 节点 → 不发编辑信号，发“不可可视化编辑”提示。
  - 引用占位对象的视图光标仍能映射回该节点的源码区间。
- 截图服务本轮仍报 `BitBlt 句柄无效`，无法做截图级人工核验；交互链路改由 Widget 自动化测试覆盖。

## 5. 已知边界

- 环境（如 `itemize`）的内容编辑仍通过双击其子节点完成，属性面板只开放环境改名。
- 标题/强调的可选参数（如 `\section[短标题]{长标题}`）未在对话框中暴露，源码保持不变。
- 节点内容被整段替换并重解析时，stableId 可能变化；已通过源码光标回退定位新节点，不影响编辑正确性。
- v2.0 未新增持久化层；源码仍由用户显式保存。

## 6. 交付文件

- `src/core/NodeEditor.{h,cpp}`、`src/core/SourceMap.{h,cpp}`（新增 `nodeById`）
- `src/ui/NodeEditDialog.{h,cpp}`
- `src/editor/VisualEditor.{h,cpp}`（可编辑交互）
- `src/app/MainWindow.{h,cpp}`（菜单 F2 / 插入 / 信号接线）
- `tests/unit/test_v2.cpp`、`tests/unit/test_v2_gui.cpp`
- `CMakeLists.txt`（项目版本 2.0.0，新增 `paper_ui → paper_core` 依赖与两个测试目标）
- `packaging/windows/PaperStudio-2.0.0-portable.zip`
