# PaperStudio v2.1 交付报告

日期：2026-11-28　版本：2.1.0

本轮完成三项能力：**citation 悬停扩展到可视化视图**、**持久化/自动保存层**、**多项目库隔离**。版本号升至 2.1.0，全部测试 11/11 通过。

---

## 1. citation 悬停扩展到可视化视图

- `src/editor/VisualEditor.{h,cpp}`
  - viewport 安装事件过滤器，捕获 `MouseMove` / `Leave`，不依赖 QTextBrowser 的事件转发；同时保留 `mouseMoveEvent` 兜底。
  - 通过已有的视图位置 → 投影位置 → AST 节点映射定位 `NodeType::Cite`，发出 `citationHover(sourceOffset, globalPos)`；离开节点或重绘时发 `citationHoverEnd()`。
  - 占位节点整体锚到命令起点，发出的 sourceOffset 正确落在 `CitationService::citationAt` 的区间内。
- `src/app/MainWindow.cpp`
  - 可视化视图与源码视图共用同一套 `onCitationHover` / `onCitationHoverEnd`，复用 `CitationCard` 富文本卡片：题名、作者、年份、期刊/会议、key、DOI；断链 key 红色标注“未在本地库找到”。
- 验证：`test_v21_gui` 实测悬停 cite 节点得到正确的源码 offset 与全局坐标，移出后正确发出结束信号。

## 2. 持久化 / 自动保存层

- `src/app/SessionStore.{h,cpp}`（新库 `paper_persist`）
  - `DocumentSnapshot`：文件路径、源码、时间戳、光标、模式、dirty；按规范化路径 MD5 分文件存 `sessions/<hash>.snapshot.json`，`QSaveFile` 原子写入。
  - `SessionState`：最后文件、光标、模式、最近文件列表，存 `sessions/session.json`。
  - `snapshotIsNewerThanFile()`：快照比磁盘文件新（或文件不存在）且 dirty 时才提示恢复；未命名文档始终可恢复。
- `src/app/MainWindow.{h,cpp}`
  - 新增“文件 → 最近文件”菜单（最多 10 项，点击直接打开）。
  - 文档变更后标题显示 `*`，`m_dirty` 跟踪源码编辑、节点编辑、引用插入/修复、撤销重做。
  - 定时自动保存（设置页可配间隔，默认 60 秒）：只写快照，不替换真实 `.tex`、不清除 dirty。
  - 启动时恢复会话：打开上次文件 → 检测更新快照 → 询问是否恢复；恢复时还原光标与源码/可视化模式。
  - 正常保存后清理对应快照；关闭窗口时保存最终状态与未保存快照。
- `src/ui/AppSettings.{h,cpp}`、`SettingsDialog.{h,cpp}`
  - 新增 `autoSaveEnabled`（默认开）、`autoSaveIntervalSec`（默认 60，范围 10–3600）、`libraryScope`（默认 Project）及对应 UI 项。

## 3. 多项目库隔离

- `src/bibliography/LibraryManager.{h,cpp}`（新文件）
  - `Mode::Project`：有项目文件时活动库与缓存位于 `<项目>/.paperstudio/library.bib` 与 `search-cache.json`；无项目或 `Mode::Global` 时回退到设置中的全局库与全局缓存。
  - 只做路径解析，无 IO，便于单测。
- `src/bibliography/LocalLibrary.cpp`
  - 新增 `setPaths()`：切换 `.bib` / meta 路径并重新载入索引，项目之间记忆完全隔离。
- `src/ui/BibliographyPanel.h`
  - 新增 `setCachePath()`，切换项目时在线检索缓存随之切换。
- `src/app/MainWindow.cpp`
  - 打开 `.tex` 时先切换 `LibraryManager` 作用域并重载活动库，再把同目录 `references.bib` / `<name>.bib` 去重并入**当前项目库**；断链检查、悬停卡片、编译用的 `writeBib` 均自动使用活动库。
  - 未命名文档首次“另存为”时同样切换作用域。
  - 设置页切换作用域后立即生效，无需重启。

## 4. 验证

- 全量构建通过（Qt 6.8.3 + MinGW 13.1 + Ninja）。
- `ctest` **11/11 通过**：新增 `v21`（快照往返/清理、恢复判定、会话与最近文件、项目库路径切换、LocalLibrary 路径隔离、配置持久化、设置 UI 往返）与 `v21_gui`（可视化悬停定位与结束信号）。
- 真实进程启动核验：窗口标题 `PaperStudio · 论文编辑器 (v2.1)`，`Responding=True`。
- 截图服务本轮仍报 `BitBlt 句柄无效`，未能完成截图级交互核验；相关交互已由 Widget 自动化用例覆盖。

## 5. 已知边界

- 自动保存只生成恢复快照，不生成历史版本链（v3 可做版本历史与差异对比）。
- 项目库位于隐藏目录 `.paperstudio/`，不自动同步到云端；云同步接口仍为预留。
- 快照 JSON 以明文保存源码，依赖本机用户目录权限保护，不加密。
