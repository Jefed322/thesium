# Thesium 暗色主题设计说明（v6.1.6）

## 1. 目标与范围

为 Thesium 增加亮色 / 暗色 / 跟随系统三态界面主题，覆盖全部产品界面：主窗口双 Shell、命令向导四页签、符号面板、欢迎页、文献与 PDF 面板、模板/设置对话框，以及源码语法高亮等自绘区域。约束：零新增运行时依赖，便携包体积不变，旧配置与旧 API 向后兼容。

## 2. 架构：语义 token 单一来源

样式不维护两份 QSS，而是把 709 行 `resources/styles/theme.qss` 中的色值替换为语义占位符（`{{canvas}}`、`{{surface}}`、`{{accentText}}` 等 50+ token）。运行时 `paper::theme::stylesheet(mode)` 按模式用对应 token 表渲染：

- `lightTokens()`：原亮色色值（与原版像素一致）。
- `darkTokens()`：深蓝灰底色阶（canvas `#0B1220`、surface `#111C2E`、border `#334155`），文本与强调色按 WCAG 对比度重新取值。
- 往返验证：亮色 token 还原后与原 QSS 逐字节一致，确保亮色零回归。

主题实现位于独立静态库 `paper_theme`（`src/ui/Theme.cpp`）。之所以独立成库，是因为 `paper_editor` 的自绘高亮也需要 `tokenColor()`；若把 Theme 放进 `paper_ui` 会与 `paper_editor` 形成循环依赖。

## 3. 模式切换与持久化

- `AppConfig::themeMode`：`0` 亮色 / `1` 暗色 / `2` 跟随系统，存于 INI 的 `ui/themeMode`，默认 `0`。
- 设置页「常规」新增「界面主题」下拉框；`MainWindow::applyConfig()` 调用 `theme::setMode()`，保存后立即生效，无需重启。
- `main.cpp` 在构造主窗口前读取配置并 `theme::apply()`，避免首帧闪白。
- 跟随系统：启动时用 `QGuiApplication::styleHints()->colorScheme()` 判定；运行时通过事件过滤器的 `QEvent::ThemeChange` 跟随系统切换（Windows 支持；其他平台至少启动时正确）。

## 4. 自绘与内联样式适配

- 源码高亮、可视化编辑、语义芯片、行号区：由静态 `theme::color::*` 改为动态 `theme::tokenColor("...")`，主题切换时随 palette 更新。
- 历史面板中残留的内联 `setStyleSheet` 色值：统一经 `theme::recolor()` 按亮色反查表重着色；亮色模式原样返回，暗色模式替换为对应 token 色。

## 5. 关键取舍

- **纸张页面**：Word 模式的纸张与 PDF 页在暗色下保留浅色（`paper` token），符合「纸张是内容而非界面」的心智，避免正文不可读。
- **主按钮**：暗色下 accent 保持 `#2563EB`，配白色文字仍有约 5.17:1 对比度，不盲目提亮。
- **提示框**：Tooltip 在暗色下反相为浅底深字，保证可读性。

## 6. 验证

- `test_theme_modes`：token 渲染、运行时切换与 palette、片段重着色、配置往返，6/6 通过。
- 全量 66 个测试可执行文件通过。
- 真实 Qt 离屏截图：亮/暗双主题各覆盖命令向导 4 页签 + 符号面板 + 主界面最终态，中文可读、无白块残留、无布局错位。截图位于 `ui-redesign/qt-capture/`。
