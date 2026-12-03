# PaperStudio UI 设计系统 v1.0

> 目标：把「Qt 原生默认外观」升级为「沉静、专注、可持续写作」的学术编辑器视觉体系。
> 适用：Qt Widgets（Windows 优先，macOS/Linux 一致）。源码唯一真相与编辑逻辑不变，本次只改视觉层。

## 1. 设计目标与用户

**用户画像**：研究生 / 高校教师 / 科研人员。典型使用场景是连续 2–4 小时写作，频繁在「源码 ↔ 可视化 ↔ 文献 ↔ PDF」之间切换，注意力集中在正文、引用与公式上。

**四条设计目标**
1. **降低视觉疲劳**：低饱和冷灰蓝主色，编辑区保持纸张白，避免大面积深色与高饱和色。
2. **强化信息层级**：用字号/字重/颜色建立「标题 > 正文 > 芯片 > 辅助信息」四级层次，一眼可辨。
3. **语义着色一致**：引用、公式、强调、错误在源码视图和可视化视图使用同一套语义色，跨视图不迷惑。
4. **可访问**：正文对比度 ≥ 4.5:1，焦点可见，状态不只靠颜色区分。

## 2. Design Tokens（具体数值与理由）

### 2.1 配色（冷灰蓝 · Slate/Blue 体系）

| Token | 色值 | 用途 | 理由 |
|---|---|---|---|
| `--canvas` | `#FFFFFF` | 源码/可视化编辑区背景 | 纸张隐喻，长时间阅读最舒适 |
| `--surface` | `#F8FAFC` | 面板底色、工具栏 | 比 canvas 略暗，建立层级而不夺目 |
| `--surface-2` | `#F1F5F9` | 行号区、代码块底、hover 底 | 第三级表面，用于"退后"的区域 |
| `--border` | `#E2E8F0` | 分割线、控件边框 | 低对比边界，避免格子感 |
| `--text-primary` | `#1E293B` | 正文、标题 | 对比度 13.9:1，远超 WCAG AA |
| `--text-secondary` | `#64748B` | 辅助信息、行号、时间戳 | 对比度 4.6:1，达标且弱化得体 |
| `--text-muted` | `#94A3B8` | 禁用文字、注释 | 仅用于非必要信息 |
| `--accent` | `#2563EB` | 主按钮、选中态、当前模式 | 学术蓝，5.2:1，沉稳不刺眼 |
| `--accent-soft` | `#EFF6FF` | 选中底、引用芯片底 | 强调的浅色版本，大面积使用不累 |
| `--accent-border` | `#BFDBFE` | 芯片边框 | 与 soft 底形成柔和轮廓 |
| `--cite` | `#1D4ED8` | 引用芯片文字 | 与主色同族，语义一致 |
| `--math` | `#7C3AED` | 公式/命令 | 紫色区分"技术内容" |
| `--math-soft` | `#F5F3FF` | 公式底 | 紫色的浅底 |
| `--success` | `#059669` | 断链检查通过、同步正常 | 绿，达标对比度 |
| `--warning` | `#D97706` | 引用断链、待处理 | 琥珀，警示但不惊吓 |
| `--danger` | `#DC2626` | 错误、冲突 | 红，仅用于真正需要立即处理的问题 |
| `--danger-soft` | `#FEE2E2` | 错误行底 | 浅红底，避免整行刺眼 |

### 2.2 字体（跨端字体栈）

| 场景 | 字体栈 | 字号 | 理由 |
|---|---|---|---|
| UI 通用 | `"Microsoft YaHei UI", "PingFang SC", "Noto Sans CJK SC", sans-serif` | 10 pt | Windows 原生 9pt 偏小，10pt 更适合 1440p |
| 源码编辑 | `"Cascadia Mono", Consolas, "Noto Sans Mono CJK SC", monospace` | 10 pt | 等宽 + 中文回退；显式指定避免 offscreen/异机中文缺字 |
| 可视化正文 | UI 通用 | 11 pt | 类 Word 阅读舒适区 |
| 可视化标题（H1/H2/H3） | UI 通用 Bold | 18 / 15 / 13 pt | 字号差 ≥2pt 才构成清晰层级 |
| 芯片/引用 | 源码字体 | 9 pt | 视觉上"退后"，不与正文争夺注意力 |
| 状态栏/辅助 | UI 通用 | 9 pt | 次要信息 |

**行高**：可视化正文行高 1.6×（约 18pt），段后距 8px。代码行高 1.35×。

### 2.3 间距（4px 基准网格）

| Token | 值 | 用途 |
|---|---|---|
| `space-1` | 4 px | 图标与文字、芯片内边距 |
| `space-2` | 8 px | 工具栏按钮间距、控件内边距 |
| `space-3` | 12 px | 面板内边距、输入框左右 padding |
| `space-4` | 16 px | 分组之间、dock 内容边距 |
| `space-6` | 24 px | 大区块分隔 |

**原则**：所有间距为 4 的倍数；不用 1px 边框堆叠出"网格感"。

### 2.4 圆角与阴影

| Token | 值 | 用途 |
|---|---|---|
| `radius-sm` | 4 px | 引用/公式芯片 |
| `radius-md` | 6 px | 按钮、输入框、combo |
| `radius-lg` | 8 px | 卡片、弹出面板、dock 内容容器 |
| `shadow-1` | `0 1px 2px rgba(15,23,42,.06)` | 悬浮卡片 |
| `shadow-2` | `0 4px 12px rgba(15,23,42,.10)` | 弹出层、tooltip |

Qt Widgets 对 box-shadow 支持有限，阴影主要用于 tooltip 与卡片容器，其余靠边框与底色区分。

## 3. 组件规范（状态齐全）

所有交互组件必须定义以下 6 种状态：

| 状态 | 视觉规则（按钮示例） |
|---|---|
| Normal | `--surface` 底 + `--border` 边框 + `--text-primary` 字 |
| Hover | 底变为 `--surface-2`，边框略深 `#CBD5E1` |
| Pressed | 底变 `--accent-soft`，文字 `--accent`，1px 内凹感 |
| Checked / Active | `--accent-soft` 底 + `--accent` 文字 + `--accent` 2px 底边框（"源码/可视化模式"切换） |
| Disabled | 文字 `--text-muted`，底 `#F8FAFC`，边框 `#E2E8F0`，不响应 hover |
| Focus | 2px `--accent` 外圈（键盘可达性，不只靠颜色） |

**主按钮（编译 PDF / 检索）**：`--accent` 实底 + 白字；hover 加深至 `#1D4ED8`；pressed `#1E40AF`。每屏最多一个主按钮。
**次按钮（检查断链 / 导入 bib）**：描边样式（transparent 底 + `--border` 边框）。
**危险按钮**：`--danger` 文字 + hover `--danger-soft` 底，仅用于删除/覆盖确认。

**芯片（引用 / 公式）**：`radius-sm`，`space-1` 内边距，9pt 等宽字；引用用 `--accent-soft` + `--cite`，公式用 `--math-soft` + `--math`。芯片是"受保护对象"，有轻微边框暗示"不可直接打字"，双击才进编辑器。

## 4. 可访问性（A11y）

1. 正文 `#1E293B` on `#FFFFFF` = 13.9:1；次级文字 `#64748B` on `#FFFFFF` = 4.6:1，均达 WCAG AA。
2. 模式切换不只用颜色：`checked` 同时有加粗文字 + 2px 底边框。
3. 键盘焦点：`QPushButton:focus-visible` / `QLineEdit:focus` 显示 2px 蓝色轮廓；Tab 顺序按「工具栏 → 编辑区 → 面板」。
4. 错误行：行号区红底 + 红色行号（双重编码，不只用色块）。
5. 字号可通过设置调整（后续迭代），当前基线 10/11pt 已高于系统默认 9pt。

## 5. 多端适配

| 平台 | UI 字体 | 等宽字体 | 注意事项 |
|---|---|---|---|
| Windows | Microsoft YaHei UI | Cascadia Mono → Consolas | 高 DPI 走 Qt 原生 scaling |
| macOS | PingFang SC → SF Pro | SF Mono → Menlo | 工具栏间距可略紧（4px） |
| Linux | Noto Sans CJK SC | Noto Sans Mono CJK SC | 缺字体时回退 sans-serif，不出现方块 |

主题通过 **QSS 文件 + 代码 token** 双层实现：QSS 负责控件外观与状态，C++ 侧 `Theme` 命名空间提供颜色常量供自绘组件（行号区、芯片、高亮器）使用，保证两端一致。主题文件随包分发，可在设置中切换（后续迭代）。

## 6. 与现有代码的映射

| 设计目标 | 落地文件 |
|---|---|
| 全局控件外观与状态 | `resources/styles/theme.qss`，`src/ui/Theme.cpp` 加载 |
| 工具栏模式切换/主按钮 | `src/app/MainWindow.cpp::createActions`（objectName 语义化） |
| 源码字体/高亮/行号区 | `src/editor/SourceEditor.cpp` |
| 可视化语义排版/芯片 | `src/editor/VisualEditor.cpp`、`src/editor/LatexFragmentObject.cpp` |
| 文献面板按钮层级 | `src/ui/BibliographyPanel.cpp` |
| PDF 预览空状态/工具栏 | `src/preview/PdfPreview.cpp` |
