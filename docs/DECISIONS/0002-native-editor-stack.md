# ADR-0002：Qt 6 Widgets 纯原生编辑引擎

- 状态：已接受
- 日期：2026-11-27

## 背景

用户要求"完全自研原生应用"且"编辑区必须纯原生自研"，Windows 优先并预留跨平台。候选：WinUI3/WPF（C#）、Qt Quick、Qt Widgets、任何 Web 编辑栈。

## 决策

采用 **Qt 6 C++ / Qt Widgets**：
- 源码视图：`QPlainTextEdit` 子类 + `QSyntaxHighlighter` + 自绘行号/错误标记。
- 可视化视图：`QWidget` + `QTextDocument` + `QTextCursor` + 自定义 `QTextObjectInterface` 绘制公式/引用/opaque 片段。
- 数学渲染：自研轻量布局器（`QFontMetrics` + `QPainter`），超范围降级源码片段。
- PDF：QtPdf 模块自绘视图。

## 理由

| 方案 | 纯原生 | 复杂文本编辑/光标控制 | 跨平台 | 结论 |
|---|---|---|---|---|
| WinUI3/WPF | 是 | 中 | 否 | 与跨平台预留冲突，排除 |
| Qt Quick | 是 | 弱（光标控制不如 Widgets 直接） | 是 | 排除 |
| Web 编辑栈 | 否 | 强 | 是 | 违反纯原生约束，排除 |
| **Qt Widgets** | 是 | 强 | 是 | 采纳 |

## 后果

- 自研编辑引擎是最大工作量与风险来源 → 必须先做 S0 验证。
- S0 未通过时收缩"可视化"范围，不放弃"源码为真相 + opaque 降级"架构原则（见 ADR-0001）。
- 本机当前无 Qt/C++ 环境，先用 Python 等价原型验证核心算法，再移植 C++。
