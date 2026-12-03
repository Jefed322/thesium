# PaperStudio MVP 集成验证报告

日期：2026-11-28
对应设计方案：§4 核心功能、§5 界面与交互、§6 阶段划分
结论：**MVP 闭环打通**——本地/在线检索 → 生成 key 入库 → 插入 `\cite` → 一键编译 → PDF 预览 → SyncTeX 反定位。

---

## 1. 本次新增/修改

| 类别 | 文件 | 说明 |
|---|---|---|
| 新增 UI | `src/ui/BibliographyPanel.{h,cpp}` | 文献面板：本地搜索、四源在线聚合、入库、插入引用、BBT/Zotero 导入、断链检查 |
| 新增编译层 | `src/compile/CompileSession.{h,cpp}` | 源码 + `.bib` → 可编译工程；片段包装 / 行号偏移 / bibliography 自动补全 |
| 改造主窗口 | `src/app/MainWindow.{h,cpp}` | 文献 dock、PDF dock、菜单/工具栏、异步编译、错误标记、SyncTeX 反定位、打开时并入同目录 .bib |
| 测试 | `tests/unit/test_mvp.cpp` | 编译准备 4 项 + 引用插入与健康检查 1 项，共 5 个用例 |
| 构建 | `CMakeLists.txt` | 新增 `paper_ui` 库、`CompileSession.cpp`、`test_mvp` |
| 修复 | `src/bibliography/BibEntry.cpp` | Qt 正则 `\u4e00` → `\x{4e00}-\x{9fff}`，恢复中文标题指纹去重 |
| 演示 | `src/app/MainWindow.cpp` | demo 的 `\chapter` → `\section` 以适配 ctexart |

---

## 2. 闭环流程（用户视角）

1. **检索**：右侧文献面板选「本地库」输入关键词，或选「在线·聚合 / Crossref / arXiv / OpenAlex / PubMed」输入题名，回车检索。在线请求在工作线程执行，UI 不冻结。
2. **入库与插入**：结果条目双击或点「插入引用」→ 自动生成 citation key（中文姓氏拼音）→ 去重合并进本地库 → 在源码光标处插入 `\cite{key}`（光标在既有 cite 内则合并 key）。源码仍是唯一真相，插入可撤销。
3. **健康校验**：「检查断链」扫描全部 `\cite/\citep`，标记缺失 key 所在源码行、列出未引用条目。
4. **编译**：Ctrl+B 或工具栏「编译 PDF」。工作目录内生成 `main.tex` + `references.bib`，Tectonic 在后台线程编译，UI 保持响应。
5. **预览与定位**：成功后 PDF 自动载入底部预览 dock，SyncTeX 索引同步加载；点击 PDF 页面反定位到源码行列。编译错误行与断链行合并标注到源码编辑器行号区。

---

## 3. 验证结果

| 项目 | 结果 |
|---|---|
| C++ 全量构建 | Qt 6.8.3 + MinGW 13.1 + Ninja，`cmake --build build` 通过 |
| ctest | **6/6 通过**（sourcemap / roundtrip / s1 / s2 / bib / mvp） |
| GUI 启动 | `PaperStudio.exe` 正常启动，源码区 / 可视化区 / 文献面板 / PDF dock 布局正常，demo 显示「引用健康：1 处引用 / 2 条文献 · 未引用 0 条」 |
| 真实编译 | 同一 wrapper 生成的 `main.tex` + `references.bib` 经 Tectonic 0.17 编译成功：`main.pdf` 44 KB、`main.synctex.gz` 2 KB；BibTeX 两轮重跑，无 undefined citation |
| 行号映射 | 片段模式 preamble = 7 行，`CompileSessionResult::lineOffset=7`，编译日志行号减去偏移得到用户源码行号 |

---

## 4. 已知限制

- **部署**：`build/` 已用 `windeployqt` 复制 Qt 运行库，但从独立桌面启动仍可能报 `Qt6Network.dll` 缺失；在 Qt PATH 环境下启动正常。v1.0 需正式安装包。
- **可视化模式**：仍为只读渲染骨架，编辑统一走源码视图（符合设计方案 §4.3 的 v1.0 边界）。
- **在线检索**：依赖网络与 Crossref/arXiv/OpenAlex/PubMed 可用性；知网/万方不爬虫，走 BBT/Zotero 与手动 BibTeX 导入。
- **编译错误定位**：仅 `file.tex:行号:` 格式日志能映射到源码；纯 LaTeX Warning 不标行。
- **片段包装**：自动套 `ctexart` + `natbib`；如果用户源码已包含完整文档但使用 `biblatex`，`\bibliography` 自动补全逻辑需扩展。

---

## 5. 下一步（v1.0）

1. citation 悬停卡片与断链一键修复。
2. 设置页：Tectonic 路径、在线源开关、缓存 TTL、样式模板。
3. 受控节点的可视化编辑（回写源码 + SourceMap 校验）。
4. 正式安装包与无 PATH 环境启动验证。
