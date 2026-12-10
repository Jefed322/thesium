# Thesium 变更记录

## 6.1.6 暗色主题 + 命令向导 2.0（2026-12-10）

作为最新正式版推出，包含此前的命令向导 2.0 融合与本次暗色主题：

- **暗色主题**：新增亮色 / 暗色 / 跟随系统三态界面主题，设置页「界面主题」即时切换、跨重启持久化。709 行 QSS 语义 token 化（50+ token），亮暗共用一份样式源；往返验证与亮色像素一致。覆盖主界面、命令向导四页签、符号面板、欢迎页、文献/PDF 面板、模板对话框与源码高亮。
- **架构**：主题实现拆为独立 `paper_theme` 静态库，避免 `paper_editor` 与 `paper_ui` 循环依赖；`QEvent::ThemeChange` 监听系统偏好变化。
- **自绘适配**：源码编辑、芯片、行号区、可视化高亮改用动态 `theme::tokenColor()`；历史内联样式经 `theme::recolor()` 按当前主题重着色。
- **命令向导 2.0**（承接 6.1.5-wizard）：四页签原生融合，表格/图片点击导入 + LaTeX 转换、公式自由输入 + 结构模板 + 符号、文献勾选生成 `\cite{}`；90 个带中文注释的符号。公式采用原生 Qt 实现，零新增依赖，便携包体积不变。
- **验证**：新增 `theme_modes` 6 用例（token 渲染/运行时切换/配置持久化/片段重着色）；全量 66 个测试可执行文件通过；真实 Qt 截图亮/暗双主题各 4 页签 + 符号面板 + 主界面，中文可读、无白块残留。
- **文档**：`docs/COMMAND_WIZARD_ARCHITECTURE.md`、`docs/COMMAND_WIZARD_UI_REPORT.md`、`docs/DARK_THEME.md`。

## 6.1.5-wizard 命令向导 2.0 原生融合（2026-12-10）

把原型四页签能力全部落进正式软件，零新增运行时依赖：

- **架构**：新增 `WizardData`（四类 LaTeX 生成 + CSV/TSV/粘贴解析）与 `XlsxReader`（Qt 内置 ZIP/XML 读取 .xlsx）两个纯逻辑模块，下沉 `paper_core`；UI 只做交互，依赖单向。架构设计与 ADR 见 `docs/COMMAND_WIZARD_ARCHITECTURE.md`。
- **命令向导**：`CommandWizardDialog` 重写为四页签——表格文件/粘贴导入与数据预览、图片文件选择与缩略图 + 相对路径、公式自由 LaTeX 输入 + 12 结构模板 + 16 可点击符号 + MathAst 结构树、文献库勾选生成 `\cite{}`；保留 `generatedLatex()` / `regenerate()` 与旧对象名，旧 GUI 用例无需改写。
- **符号面板**：8 类共 90 个符号，按钮直接显示字形、LaTeX 命令与中文注释，支持按名称/命令/注释搜索；旧的 4 类 `symbols()` 接口兼容。
- **UI 优化**：按 ui-design-optimizer 五阶段审计与改版；真实 Qt 截图修复符号注释不可见、公式符号条静态、空表生成空行、引用芯片乱码四项缺陷。报告见 `docs/COMMAND_WIZARD_UI_REPORT.md`。
- **公式引擎**：按用户确认采用原生实现，未引入 WebEngine / MathLive，便携包体积不变。
- **验证**：Qt 6.8.3 / MinGW 13.1 全量构建通过；新增 `command_wizard_gui` 8 用例，65/65 测试可执行文件通过；真实组件截图 4 页签 + 符号面板，中文可读、无重叠。
- **版本**：CMake 版本仍为 6.1.5，`6.1.5-wizard` 为文档标识，不影响安装包名与 CI 产物。

## 6.1.5-endnote.2 文献工具接入界面（2026-12-10）

承接 6.1.5-endnote.1 的后端能力，补齐交付说明中「已纳入后端、尚无 UI 入口」的四项界面缺口：

- **文献工具对话框 `BibToolsDialog`**：四个页签分别对应高级检索、智能分组、同步与校验、参考文献预览；文献面板新增工具按钮行。
- **高级检索**：把 `LibraryQuery` 的完整筛选（分组 / 标签 / 星级下限 / 已读 / 年份区间 / 仅附件 / 仅回收站）、匹配方式、字段范围、大小写与排序条件暴露到界面；结果可一键回显到文献面板。
- **智能分组**：支持新建、编辑、删除与规则表（13 字段 × 11 运算符），保存后写入 `.paper-meta.json`；分组树增加「智能分组」节点，选中即按规则实时显示成员，且不接收拖入。
- **同步与校验**：显示外部 `.bib` 变更状态，提供三方合并（冲突一律保留内存版本并列出明细）与全库体检清单。
- **参考文献预览**：由主窗口注入当前正文源码，按引用顺序生成列表并标出断链 key，支持复制。
- **架构约束**：源码仍是唯一真相，预览不修改正文；新增能力均为追加式，旧接口签名不变。
- **验证**：Qt 6.8.3 / MinGW 13.1 全量构建通过；新增 `bib_tools_gui` 7 个用例，`ctest` 65/65 通过。
- **版本**：CMake `project(PaperStudio VERSION 6.1.5)` 保持不变，避免影响安装包文件名与 CI 产物名；`6.1.5-endnote.2` 为文档标识。

## 6.1.5-endnote.1 文献管理增强（2026-12-10）

以 EndNote 核心能力融合 LaTeX 文献工作流为目标，新增 4 个纯逻辑模块并加固文献库 I/O：

- **LibraryQuery**：字段前缀语法（`author:` / `year:` / `tag:` / `doi:` …）、多短语 All/Any/精确短语、分组/标签/星级/已读/年份区间/附件/回收站筛选与 7 种排序。
- **SmartGroup**：EndNote 式智能分组，13 字段 × 11 运算符，规则持久化在 `.paper-meta.json`，成员实时计算不落盘。
- **BibSync**：外部 `.bib` 修改检测（size / mtime / SHA-256 三级指纹）与三方合并；冲突一律保留内存版本并上报，不做猜测合并。
- **BibValidator**：引用键 / DOI / 年份 / 页码 / 卷期 / 类型 / 附件校验，Info / Warning / Error 分级。
- **LocalLibrary**：`load()` 区分文件缺失与读取失败（失败不再静默返回空库）；`saveChecked()` 原子写 + `.bak` 备份 + 错误上报；`add()` 新增 key 冲突策略（默认改名而非静默覆盖）；新增标签 CRUD、外部变更检测与合并。
- **CitationService**：`updateCitation` 增删已有引用 key（清空后整条移除）、`removeKeyFromCitations`、`renameKeyInCitations`、`collectCited`、`bibliographyPreview`（按引用顺序、断链可见）。
- **验证**：Qt 6.12.1 / MinGW 16.2 全量编译通过（161/161）；新增 `test_bib_manage` 约 30 用例；原仓库存在中文路径下 moc 失败的问题，需在纯英文路径构建。

## 6.1.5 接入本机 TeX 发行版（2026-12-09）

实机反馈：「电脑本地装了 TeX，但 Thesium 只会用内置 Tectonic，首次编译要下 2.8 GB 宏包」。
这一版把「外部 XeLaTeX」从「透传一个命令名」做成完整编译方案：

- **一键检测本机引擎**：设置 → 编译与引擎 → 「检测本机…」，扫描 PATH、`C:/texlive/<年>/bin/windows`、
  `%LOCALAPPDATA%\Programs\MiKTeX`、`Program Files\MiKTeX*`、`/Library/TeX/texbin` 等位置，执行 `--version`
  识别发行版与版本，列出「TeX Live 2026（XeLaTeX）」这样的条目，选中即填入路径。引擎自检窗口也做同样的探测，
  检测到本机发行版时提供「使用已安装的引擎」。
- **多趟编译与参考文献**：第 1 趟产出 `.aux`/`.bcf`；按源码自动判断参考文献工具（`biblatex`/`\addbibresource` → biber，
  `\bibliography`/`\cite` → bibtex）并在同一目录执行；第 2、3 趟只在日志明确要求重跑（`Rerun to get cross-references right`、
  `Please (re)run Biber` 等）时继续，最多三趟，病态文档不会死循环。
- **错误可定位**：XeLaTeX 统一加 `-file-line-error -interaction=nonstopmode`，同时兼容 `! ...` + `l.12` 的两行式老输出，
  编译面板仍按行号跳转。
- **自检按引擎分支**：Tectonic 档案检查宏包缓存目录可写性、宏包是否已缓存、镜像连通性、缓存盘余量；
  XeLaTeX 档案改查宏包库（`ctexart.cls`、`xeCJK.sty`）、输出目录可写性、`biber`/`bibtex` 是否存在、磁盘余量。
- **设置页按档案联动**：只有选中 Tectonic 时才显示缓存目录 / 镜像地址 / 仅用本地缓存三项，避免对着 XeLaTeX 调无效参数。
- **实测**：本机 TeX Live 2026（`D://texlive//2026//bin//windows`）编译 `ctexart` 中文文档成功出 PDF；
  全量 ctest **63/63**（`engine_check` 扩到 20 项、`settings_engine` 扩到 17 项，含真机引擎探测用例）。

## 6.1.4 首启引导页与引擎自检（2026-12-09）

兑现实机报告第三批第 14、15 项，把「第一分钟」和「第一次编译」的坑提前暴露：

- **首启引导页**：不再启动即塞一篇示例文档。没有命令行文件、也没有上次会话时，中央区域显示四选一
  （新建空白 / 打开已有 / 从模板新建 / 查看示例）+ 最近文件 + 引擎状态条 + 「首次编译需下载约 2.8 GB 宏包」提示。
  「帮助 → 欢迎页」（`Ctrl+Shift+F1`）随时可回到开始页；「关闭文档」后也回到开始页；底部「启动时显示此页」可关闭。
  开始页是独立中央控件，不销毁两套 Shell，点任意入口后原样恢复编辑器。
- **引擎自检与一键修复**：编译菜单新增「引擎自检…」，逐项检查可执行文件、`--version`、宏包缓存目录是否存在/可写
  （os error 5 的直接原因）、宏包是否已缓存、宏包源 443 连通性、缓存盘余量。一键修复会创建缓存目录、
  把缓存改到 `%APPDATA%\Thesium	ectonic-cache`、关闭「仅使用本地缓存」；「预下载宏包」用一篇最小文档提前完成下载并支持取消；
  「打开引擎设置」直达镜像与路径配置。
- **编译前预检**：引擎缺失时不再走完整准备流程后抛一个「0 错误 0 警告」的失败框，而是直接打开自检窗口。
- **验证**：新增 `test_engine_check`（12 项纯逻辑用例）与 `test_welcome_gui`（6 项 GUI 用例，含可选截图）；
  `test_mainwindow_menu` 扩到 13 项（欢迎页入口、四选一进入编辑器）；全量 ctest **63/63**。

> 品牌更名：2026-11-28 起对外展示名由 PaperStudio 改为 **Thesium**。技术标识（公网域名、环境变量、qrc alias、资产文件名）与历史版本记录保持不变。

## 6.1.3 实机体验报告第二批（2026-12-09）

依据同一份报告的第二批清单（第 8～12 项），把「能跑」推进到「像个成熟产品」。

- **命令行 / 关联打开不再塌成 160×28（P1-7）**：文档改为在构造期加载，`show()` 时窗口几何已确定；主窗口增加 `setMinimumSize(960,640)` 硬下限；`restoreWindowLayout()` 会校验恢复出的几何——低于最小尺寸或不在任何屏幕内时回退到 1440×900 并居中，坏状态不会再被反复继承。版本号改为由 CMake 的 `PROJECT_VERSION` 经编译期常量注入，杜绝三处不一致。
- **模式按钮与外壳失同步（P1-9）**：`m_lastMode` 成为唯一状态源，按钮 checked 一律由它派生（`syncModeActions()`）；`setViewMode()` 在模式未变时也做一次 `ensureShellMatchesMode()` 自愈，卡死的界面点一下按钮即可恢复，不必重启。
- **Ribbon 高度与密度（P2-11）**：页签 32 px、内容区最小 96 px（原 64 px），按钮最小 30 px 高（原 22 px）、内边距 7×10；组内最多直接展示 6 个按钮，超出部分折叠进「更多」菜单——「段落」组 9 个按钮不再被截断成「段间距…」。
- **首次编译可见、可取消、可换源（P2-12）**：`CompileService` 改为轮询式运行引擎，回报「下载宏包 → 生成格式 → 编译 → 出 PDF」四阶段进度；新增模态进度条与「取消编译」；新增 `--only-cached` 离线模式、`--bundle` 镜像地址与 `TECTONIC_CACHE_DIR` 缓存目录三项配置；超时与取消都会在日志与状态栏给出明确说明。
- **设置页补上最缺的两项（P2-13）**：「常规」页新增「配置文件夹」只读路径 + 一键打开；「编译与引擎」页新增「宏包缓存目录」（浏览/打开/清理缓存，带二次确认）、「宏包镜像地址」、「仅使用本地缓存」。
- **编译菜单补齐（第二批第 11 项）**：新增「停止编译」（`Ctrl+Shift+F5`）、「显示编译日志」（`Ctrl+Shift+L`）、「清理构建目录…」、「引擎设置…」（直达设置第 3 页）；视图菜单拆成「模式 / 面板」两个子菜单 + 布局与节点编辑两组。
- **三种布局各自记住尺寸**：切换模式时先把当前壳的分栏尺寸写回配置，切入后按目标壳自己的记录恢复；恢复结果若把任何面板压到低于其最小宽度，自动退回该壳的默认比例。
- **文件关联与卸载注册（P2-14）**：`install.ps1` 写入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\Thesium`（显示名/版本/大小/卸载命令，「设置 → 应用」可见），并注册 `Thesium.TeX` ProgID 与 `.tex` 关联（已有其他关联时不抢占，只加入「打开方式」）；`uninstall.ps1` 反向清理并支持 `-PurgeUserData`。两个脚本改为 UTF-8 BOM，避免 Windows PowerShell 5.1 把中文注释按 ANSI 解码导致语法错乱。
- **测试**：`mainwindow_menu` 增至 11 项（新增窗口最小尺寸、命令行打开、模式一致性、编译菜单、视图子菜单）；`ribbon_gui` 增至 7 项（组内折叠、内容区高度与按钮高度）；`settings_engine` 增至 10 项（宏包配置往返、引擎输出阶段识别、设置页控件存在性）。全量 ctest 61/61 通过。

## 6.1.2 实机体验报告修复（2026-12-09）

依据《Thesium 6.1.1 实机试用报告》的第一批问题清单修复，重点消除「第一分钟劝退」的四个 P0 阻断项。

- **默认布局不再是 62 px（P0-1/P0-2）**：`LatexModeShell` 给源码编辑器设 `minimumWidth(420)`，大纲面板限宽 180–380 px 且分栏不可折叠；`WordModeShell` 同样给导航区限宽 180–360 px、纸张区最小 420 px。编辑器不再充当「余数」。
- **新增布局恢复入口**：视图菜单与工具栏加「重置布局」（`Ctrl+Shift+0`）和「专注写作」（`Ctrl+Shift+F11`）；三种布局态各自的比例仍按 shell 分别保存。
- **文件菜单补「新建」（P0-4）**：新增「新建」（`Ctrl+N`，附可编译的 ctexart 骨架）、「从模板新建…」、「导出 PDF 副本…」、「打印…」、「关闭文档」（`Ctrl+W`）、「设置…」、「退出」。
- **编辑菜单补齐基础编辑项（P1-5）**：新增剪切/复制/粘贴/全选与「查找与替换…」（`Ctrl+F`），按当前焦点控件分发到代码模式或排版模式；「设置」从编辑菜单移到文件菜单。
- **编译失败不再是「0 错误」（P0-3）**：`CompileLogPanel` 区分「引擎未能完成编译」与「文档排版错误」，引擎级失败时不再显示「0 错误 0 警告」；完整 stderr 自动写入日志页并落盘到 `%APPDATA%\Thesium\logs\last-compile.log`，新增「复制日志」「打开日志文件」按钮；失败弹窗改为可展开详情 + 一键复制全文，不再只给 120 字截断提示。
- **A4 纸张比例（P1-6）**：`PaperPageWidget::syncPageSize()` 此前单独压窄宽度、高度固定 1123，容器一窄就变成 360×1123（比例 0.32）的「竖条纸」。现按 1:√2 等比缩放整页，并新增 `pageScale()` 供状态显示。
- **状态持久化与配置目录（P1-8）**：保存并恢复窗口几何、`QMainWindow` dock 状态、侧栏/任务台/日志显隐与最大化状态；配置统一到 `%APPDATA%\Thesium\Thesium.ini`（显式 INI 路径，不再依赖组织名推导），文献库、任务库、快照、版本历史同目录；启动时把 `AppData\LocalLow\PaperStudio\PaperStudio` 的旧数据补齐迁移。
- **版本号与品牌残留（P1-10）**：标题栏显示完整三段版本号（此前 `section('.',0,1)` 截断成 `v6.1`）；`QCoreApplication` 组织名/应用名改为 `Thesium`；`TRIAL_GUIDE` 的编译快捷键由错误的 `Ctrl+B` 更正为 `Ctrl+Return`。
- **命令行打开**：`main()` 解析首个文件参数并交给 `MainWindow::openExternalFile()`，在 `show()` 之后加载，避免加载期改动窗口几何。
- **测试**：新增 `mainwindow_menu`（6 项，覆盖新建/剪贴板/查找/重置布局/完整版本号）与 `shell_gui` 3 项（引擎失败文案、A4 比例、大纲限宽）；全量 ctest 61/61 通过。

## 6.1.1 预览首面与排版模式修复（2026-12-09）

修复 6.1.0 用户反馈的两个高频问题，并补上排版模式的快捷键与选区回归。

- **PDF 预览首面缺失**：`QPdfDocument` 的页面索引是 0-based，而 `PdfPageWidget`/`pageScale` 一直按 1-based 传入；结果是第 1 个预览页渲染了 PDF 第 2 页，真正第 1 页从未显示，最后一页还可能空白。现统一在文档边界转换为 `page - 1`，并新增整页颜色测试锁定「第 1 个预览页 = PDF 第 1 页」。
- **模式更名**：`源码模式` → `代码模式`，`可视化模式` → `排版模式`；菜单、Ribbon、状态栏、错误提示与工具提示同步更新，并补充两种模式的适用场景说明。
- **排版模式快捷键**：改为在 `VisualEditor` 内直接处理 `Ctrl+B/I/U`、`Ctrl+1/2/3`、`Ctrl+L/E/R`、`Ctrl+Shift+7/8`，避免 `QTextEdit` 抢占 `ShortcutOverride` 导致父窗口 `QShortcut` 失效；`Ctrl+Z/Y` 显式转发到 `DocumentModel` 的撤销/重做，避免本地文本撤销破坏投影。
- **居中失灵与重复段落**：`center`/`flushleft`/`flushright` 外壳的锚点改为 `formattingOnly`，不再参与文本插入与节点命中；同时按「包含环境起点的文本块」设置段落对齐，修复点击居中后正文重复、对齐不生效或无法取消的问题。
- **选区末字符丢失**：`mapViewRangeToSource()` 的 inclusive 末端改为 `s1 - s0 + 1`，修复选中两个字只加粗一个字、复制/剪切少最后一个字符的问题。
- **测试**：新增 `visual_actions` 7 项与 PDF 首面颜色测试 2 项；全量 ctest 60/60 通过。

## 6.1.0 EndNote + TeXstudio 综合集成（2026-12-04）

把 EndNote 教学页中的文献管理能力与 TeXstudio 的完整 IDE 能力按「等价映射」嵌入 Thesium，不复制专有 UI，不绕过数据库权限。

- **文献管理（P1–P5）**：`.bib` 真源 + 旁车 JSON v2（分组/星级/已读/附件/笔记/回收站）；两级分组、拖拽、条目编辑、查重合并、导入过滤器中心、导出中心；BibTeX/ENW/RIS/NBIB/CIW 多格式导入，GB18030 回退；PDF 文件夹批量导入与 DOI 提取；arXiv/Crossref/OpenAlex/PubMed 开放 PDF 链接定位（仅提供链接 + 手动关联）；GB/T 7714 作者上限、标识空格、等/et al、电子文献引用日期选项与 CSE 分支；样式管理器支持 `.csl` 导入与 `.ens` 路径登记（不解释、不随包分发）。
- **IDE 能力（T1–T4）**：AST + charStyles 语义高亮、命令/环境/引用/标签补全、环境折叠、输入时实时诊断并复用编译建议文案；正则/区分大小写/全字查找替换；列选与多光标入口、环境感知智能缩进、符号面板、表格/图片/公式/引用命令向导、快捷键映射；宏录制/回放与缩写片段展开并持久化；设置页扩展为 7 页，新增引擎配置档案（默认 Tectonic、可选外部 XeLaTeX）与 UTF-8/GB18030 工作副本编码。
- **集成（P6/T5）**：主窗口菜单/Ribbon 接入导入中心、导出中心、查重、样式管理、PDF 导入、开放全文、符号面板、命令向导、快捷键与宏；文献信号直通样式管理与全文查找；编译链路按配置档案选择引擎。
- **测试**：新增 9 组测试，全量 ctest 59/59 通过；真实论文全流程 E2E 继续通过。

## 6.0.0 写回式 track-changes（2026-12-01）

解禁 6.0.0 候选中唯一与「源码唯一真相」架构兼容的一项：把 Word 式修订真正写回 `.tex`，不再只依赖 `.paperstudio` 旁车文件。

- **修订写回源码**：新增 `src/core/RevisionCodec`，用 `\tsins{id|author}{text}` / `\tsdel{id|author}{text}` 标记插入与删除；`\providecommand` 幂等注入导言区，Tectonic/XeLaTeX 直接编译不报未定义宏。
- **解析与合并**：`parse/find/accept/reject/acceptAll/rejectAll` 全为纯函数，畸形标记跳过、花括号转义安全；接受=插入去壳留文本/删除整段移除，拒绝反之，全部产出 `RevisionEdit`（pos/removed/inserted）交给 `DocumentModel::applyEdit` 单步落盘、单步可撤销。
- **可视化呈现**：SourceMap 识别 `tsins`/`tsdel` 节点，只显示第二参数文本并逐字符锚定到源码，插入蓝色、删除红色，宏壳不裸露；opaque 片段（TikZ 等）逐字节保留。
- **UI 入口**：「校对 → 修订标记…」提供标记插入、标记删除、接受修订、拒绝修订四种操作。
- **环境修复**：新构建目录缺 Qt 运行时导致 `test_v51_visual.exe` 报 `找不到 Qt6Gui.dll`（0xc0000135）；已用 `windeployqt` 部署运行时与平台插件，`tools/deploy_qt_runtime.ps1` 改为自动探测 Qt 路径，不再硬编码 `G:\Qt`。
- **测试**：新增 `revision_codec` 13/13（含解析、幂等导言区、接受/拒绝、转义、撤销、opaque 保护、SourceMap 渲染与往返）；全量 ctest 见下方验证记录。
- **版本**：CMake / 应用版本升至 6.0.0；服务端仍为 5.7.0。

## 5.9.3 编辑体验与引用呈现优化（2026-11-30）

针对真实用户导入论文模板后的四处体验问题做集中优化，全部改动通过 45/45 全量测试。

- **源码自适应换行**：源码编辑器改为按控件宽度软换行（`WidgetWidth` + `WrapAtWordBoundaryOrAnywhere`），拖拽分栏或改变窗口宽度时实时重排；行号按逻辑行绘制，折叠行不重复编号，语法高亮与错误定位保持不变。
- **PDF 预览首页复位**：`loadPdf` 后新增 `resetToStart()`，在布局稳定后再复位滚动条到第一页顶端，修复预览从第二页开始或看不到首页的问题。
- **引用格式实时更新**：文献面板新增「更新引用格式」按钮，按选中的 GB/T 7714、APA、IEEE 等样式重排全文引用：源码中的 cite 命令统一切换到对应 natbib 命令，可视化同步呈现 `[1,2]` 或 `(作者, 年份)`，PDF 编译时采用匹配的参考文献样式。
- **可视化源码片段治理**：`\vspace`、`\small`、`\noindent`、`\setcounter` 等纯排版命令在类 Word 视图中隐藏（源码无损保留）；`\TeX`/`\LaTeX` 等已知文本命令显示排版后的字面文本；引用对象按当前格式呈现为接近 PDF 的纯文本，不再显示 cite key 黄色芯片。
- **测试**：新增源码换行、PDF 重载回首页、隐藏排版命令、引用格式切换四组用例；全量 ctest 45/45。
- **版本**：CMake / 应用版本 / Windows 打包默认版本升至 5.9.3；服务端仍为 5.7.0。

## 5.9.2-hf1 编译资源镜像修复（2026-11-30）

修复导入含相对路径素材的 LaTeX 工程后 Tectonic PDF 预览失败的问题。根因是编译准备阶段只把 `main.tex` 与 `references.bib` 写入 `.paperstudio-build`，而 `\includegraphics{figures/...}` 等相对资源仍在原始工程目录，构建目录中找不到图片。

- **自动镜像资源**：`prepareCompile` 新增 `sourceDir` 参数，由 `onCompile` 传入当前 `.tex` 所在目录；自动复制 `figures/`、`images/`、`figs/`、`pictures/` 常用素材目录，以及源码中 `\includegraphics`、`\input`、`\include`、`\addbibresource`、`\bibliography` 引用的相对文件。
- **路径安全**：跳过绝对路径、含 `..` 的路径、隐藏构建目录与版本目录，避免递归复制或覆盖用户原始文件。
- **测试**：新增 `mirrorsReferencedFigures` 用例；修复一个括号配对语法错误；全量 ctest 45/45 通过。
- **版本**：沿用 5.9.2；本次为功能热修复，运行中的实例已包含修复。

## 5.9.2 全量模板画廊（2026-11-30）

把 `supresu/Latex-Templates` 模板目录完整搬进“模板与样式”对话框，作为可视化模板选择。该仓库本身是目录型资源（README + 预览图 + 官方仓库链接），因此内置项提供可编辑起始稿，官方完整排版工程仍通过来源链接获取。

- **30 个内置条目**：19 个高校学位论文/开题报告/报告模板（TJU、UCAS×2、UESTC×2、SJTU、HIT、BUPT、GU、HUST、WHU、NJU、Tongji、SCUT、CQU、SCNU、XJTU、ZJU、CHD），11 个简历/CV 模板（awesome-resume、latexcv、billryan、liweitianux、myCV、classycv、resumake、Data-Engineer、Awesome-CV、Overleaf、Creodocs）。
- **可视化画廊**：缩略图卡片、双列网格、分类筛选（学位论文/简历/CV/期刊/报告）、关键词搜索与数量统计；卡片缩略图使用起始稿首页裁切，右侧显示完整首页预览、学校/项目、许可、语言、来源链接和起始稿源码。
- **两种套用方式**：“只套用导言区”保留当前正文；“从模板新建整篇”载入完整起始稿并进入撤销栈。旧文档不会静默覆盖，替换前有确认。
- **可编译起始稿**：学位论文含封面、目录、四章正文、三线表示例与参考文献；开题报告、报告、各类 CV 分别生成对应结构。30 份起始稿逐份 XeLaTeX 编译通过。
- **资源与归属**：卡片与详情预览由 30 份内置起始稿首页渲染，随 qrc 内置；保留上游 GPL-3.0 许可证文本与每个模板的来源链接。
- **测试**：新增 `test_template_gallery`，覆盖 30 个目录条目、预览资源、来源链接、分类/搜索计数、导言区套用；全量 ctest 45/45。
- **版本**：CMake / 应用版本 / Windows 打包默认版本升至 5.9.2；服务端仍为 5.7.0。

## 5.9.1 标题内图表显示修复（2026-11-30）

修复真实用户文档中“图片和表格仍显示为 LaTeX 源码”的问题。根因是插入图片/表格时光标位于 `\section{...}` 的标题参数内，生成了 `\section{\includegraphics...\begin{tabular}...}`，标题节点只按纯文本投影，整段源码因此裸露。全量 ctest 44/44 通过。

- **标题内图表拆解**：标题参数内存在图片/表格时，先显示标题文字，再把 `\includegraphics` 与 `tabular` 解析为独立可视化对象，不再显示整段源码。
- **对象块独立成段**：表格/图片前后若没有换行，渲染时强制另起段落，避免图片、表格与正文挤在同一行。
- **消除行距空白**：对象块不再叠加 1.6 倍行高（此前 380px 的对象块会前进 608px），图片与表格之间的半屏空白消失。
- **插入保护**：光标位于标题参数内时插入表格/图片，会自动移动到标题结束花括号之后，并补足空行，避免再次生成非法嵌套。
- **旧文档结构修复**：渲染时若检测到标题参数内含图表，会自动把标题文字与图表拆开并回写源码（可撤销），使旧文档不仅能可视化显示，也恢复为可编译的 LaTeX 结构。
- **测试**：新增紧凑图表语法、标题内图表拆解、标题内插入保护三组用例；全量 ctest 44/44。
- **版本**：CMake / 应用版本 / Windows 打包默认版本升至 5.9.1；服务端仍为 5.7.0。

## 5.9.0 可视化编辑成熟化（2026-11-30）

可视化编辑模式从“文本芯片”升级为可直接阅读的版式预览，并补齐引用格式与 Word 式上下文菜单。全量 ctest 44/44 通过，端到端写入测试通过，主程序 `Thesium.exe` 构建并实机启动。

- **表格与图片可视化**：表格、图片不再显示 `▦ 表格(lc)`、`▧ 图片(figure.png)` 占位字符。表格绘制表头底色、斑马行、网格与外框，支持单元格文字、`%` 转义清洗及基础 rowSpan/colSpan；图片按 `width=0.x\textwidth` 缩放、居中显示，缺图时显示占位卡片。对象数据取自节点真实源码而不是投影占位文本，复制源码时仍保持无损往返。
- **段落版式**：新增首行缩进 2 字符（按当前字体“中”字宽度计算）、行距与段后距；标题、caption、列表项、表格与图片块不套用正文首行缩进，图片块居中。右键“段落”菜单可即时调整对齐、行距、段后距与首行缩进。
- **引用格式**：新增 17 种格式：GB/T 7714-2015 顺序编码制与著者-出版年制、APA 7、MLA 9、Chicago 17 作者-年份/注释-书目、IEEE、Vancouver、Harvard、ACS、AMA 11、Nature、Science、Cell、Elsevier、Springer、CSE。文献面板增加格式下拉、实时预览与“复制格式化引用”，选择持久化到 `citation/styleId`。当前格式用于预览与复制，不改变 LaTeX 编译时的 `.bst`/CSL 输出。
- **Word 式右键菜单**：替换原精简菜单，提供撤销/重做、剪切/复制/粘贴/全选，字体（加粗/斜体/下划线、6 档字号、4 种颜色），段落（4 种对齐、4 档行距、3 档段后距、首行缩进开关），插入（表格/图片/引用文献），以及节点编辑与源码操作。右键落在选区内时保留原选区，否则移动光标到点击处。
- **运行库部署**：`tools/deploy_qt_runtime.ps1` 在 `windeployqt` 后补齐全部平台插件；修复 `QT_QPA_PLATFORM=offscreen` 的 E2E 因缺少 `qoffscreen.dll` 无法启动的问题。
- **测试**：新增 `test_v6_visual_citation`，覆盖 17 种格式目录、国标 `[J]`/页码输出、可视化文档中 table/image 对象与首行缩进。全量 ctest 44/44。
- **版本**：CMake / 应用版本 / Windows 打包默认版本升至 5.9.0；服务端仍为 5.7.0。

## 5.8.0 客户端投稿包与问题中心（2026-11-30）

把 v5.7 的服务端治理能力接到桌面端，并补齐投稿与编译排错两条日常链路。主程序 `Thesium.exe` 构建通过，新增 `test_v5_submission`、`test_v5_compile_panel` 两组 ctest。

- **协作房间面板**：新增“同步 → 协作面板…”，只读展示服务器/房间/当前用户、在线成员（presence）、admin 房间表、指标页与审计表；无配置时提示先到设置页填写；通过 `HttpCollaborationProvider` 的 `listPresence(docId)`、`fetchRooms`、`fetchMetrics`、`fetchAudit` 读取 v5.7 接口，非 admin token 会显示明确权限提示。
- **投稿包导出**：新增“文件 → 导出投稿包 (.zip)…”。`SubmissionPackager` 自实现 store ZIP（无外部 zip 依赖），打包主 `.tex`、`.bib`、图片、`cls/sty`、编译 PDF、编译日志、投稿信模板、`submission-report.json` 与 `README_SUBMISSION.txt`。
- **投稿预检**：打包前检查 `\input/\include`、`\includegraphics`、`\bibliography/\addbibresource` 是否存在，并把源码 citation key 与本地文献库比对；缺失资源标 error，未知 key 标 warning，`\author`/致谢标 info。
- **双盲匿名**：可选替换 `\author`、`\thanks`、`\email`、`\affiliation`、`\institution`、`\orcid`，并附 `ANONYMIZATION_NOTE.txt`；提示 PDF 元数据与辅助文件仍需人工复核。
- **编译问题中心**：`CompileLogPanel` 升级为问题中心：全部/仅错误/仅警告筛选、按消息/文件/行号搜索、多选复制、双击或“定位”跳转源码行；日志原文保留在“日志”页，摘要显示错误/警告数量与耗时。
- **测试**：`test_v5_submission` 覆盖匿名替换、资源与 citation 预检、ZIP 结构与元文件；`test_v5_compile_panel` 覆盖筛选/计数/搜索、行号偏移与跳转信号、协作面板未配置提示。
- **版本**：CMake / 应用版本 / Windows 打包默认版本升至 5.8.0；服务端仍为 5.7.0（本版未改服务端）。

## 5.7.0 协作服务端治理与客户端收敛（2026-11-30）

服务端从「能协作」推进到「可治理、可审计、可恢复」，并把客户端协议补齐到同一版本。服务端 19/19 测试通过，协作相关 ctest 3/3 通过，主程序 `Thesium.exe` 构建通过。

- **快照一致性**：`POST /api/snapshot` 与 WS `snapshot` 引入乐观锁，`baseSeq` 必须等于当前 `latestSeq`，否则返回 409 / `stale_snapshot`；保存成功在同一事务内删除 `seq <= baseSeq` 的 ops，避免 ops 表无限增长。客户端按 50 个本地 op 或 30 秒空闲触发快照上传，收到 `stale_snapshot` 后重置基线并重同步。
- **广播收敛修复**：快照广播现在携带 `text`，其他客户端收到后重置本地 CRDT 基线；此前只广播 seq，服务端压缩旧 ops 后会导致接收端状态永久分叉。
- **增量分页**：`GET /api/ops?limit=` 与 WS `hello` 返回 `hasMore`，客户端按最后一条 op seq 继续拉取，避免大房间一次拉爆。
- **presence 生命周期**：服务端用自身观测时间写入 `last_seen`，默认 90 秒 TTL；`GET /api/presence` 默认过滤过期记录，`includeStale=1` 仅 admin 可用；后台每 30 秒清扫。
- **房间治理与配额**：新增 `GET /api/rooms`、`DELETE /api/rooms/{doc}`（先归档 JSONL 再删除，幂等）、`GET /api/metrics`、`GET /api/audit`；ops 单房间、snapshot 单份均设配额，超限返回 413。
- **认证轮换与审计**：支持 `PAPERSTUDIO_COLLAB_TOKENS_FILE` JSON token 文件、`expiresAt` 过期、按 mtime 热加载；同一来源认证失败超阈值返回 429，合法 token 不受失败计数影响；ops/snapshot/房间删除写入审计表。
- **客户端协议**：WebSocket 连接 URL 带 `since`，hello 直接下发快照 + 尾部 ops；`submitOperations` 带 `ack` 并维护待确认计数；新增 `uploadSnapshot`、`requestOperationsSince`、`resync`；MainWindow 接入 ack、快照上传、快照应用与 `stale_snapshot` 重同步。
- **测试**：新增 `tests/server/test_server_v57.py` 11 项专项测试（CAS/压缩、配额、分页、WS 快照重放与广播、presence TTL、sweeper、房间/指标/审计/删除、token 文件过期与热加载、失败限流）；`test_v5_websocket` 适配新协议并新增 5 项用例，共 12 项通过。
- **版本**：CMake / 应用版本 / CI `APP_VERSION` / Windows 打包默认版本统一升至 5.7.0；服务端 `/api/health` 返回 5.7.0。

## 5.6.0 开发中：四线并进（2026-11-30）


本版本为原生 C++/Qt 架构上的大版本迭代。已于 2026-11-30 在本机补装 Qt 6.8.3 + MinGW 13.1.0 + CMake 3.31.10 + Ninja 1.11.1 并完成完整编译与全量测试验证：

- **LaTeX 三栏**：大纲 / 源码 / PDF 分屏，可拖拽折叠，SyncTeX 语义级双向定位；`CompileCache` 编译产物缓存就绪。
- **任务系统**：SQLite 任务看板（状态/进度/期限/关联文档）+ 多文档工作区；每个文档独立 `DocumentSession`，编译目录隔离，LRU 上限 8。
- **参考文献**：`.bib/.enw/.ris` 导入、CSL 样式仓库、`pandoc --citeproc` 独立进程完整 CSL 渲染（QJSEngine 因 citeproc-js 的 CPAL/AGPL 双许可默认关闭，需法务门禁）；`CompileSession` 支持预渲染 bbl，不再硬编码 plainnat。
- **Word 增强与集成**：`PageLayoutEngine` + `PageCanvasHost` 逐页渲染（页眉/页脚/页码），Word 壳工具栏可在「连续编辑纸张 / 分页画布」间切换；旁车修订/批注、命令总线、格式刷已建库并附单测。
- **结构化编辑接入**：双击/右键/F2 编辑表格时进入 `TableCanvasWidget`（支持 multicolumn/multirow 无损往返），公式进入 `FormulaEditorDialog` 双视图；每次提交为单步可撤销的源码替换。
- **多编辑器实例**：新增 `DocumentEditorHost`，每个任务文档拥有独立的源码编辑器、Word 编辑器与两套 Shell；任务标签切换时替换中央 Shell，Ribbon 挂到当前 Shell，编辑状态互不干扰。
- **保真分档联动**：新增「保真复核」入口，按 Word COM → LibreOffice → Compat 自动分档，复核 PDF 直接载入右侧预览；无 Word 环境明确提示无法承诺像素级 Exact。
- **转换升级（P5）**：新增 `DocxImportPipeline`：Word 特有结构探测（修订/批注/域/内容控件/OLE/SmartArt 等）、不透明宏保护与还原、`IncrementalParser + StructureConverter` 结构校验、`LossReport` 损耗报告；导入结果作为**新任务文档**打开，绝不覆盖当前文档真相。导出支持 `--reference-doc` 与源码风险提示。
- **结构回写与模板/样式**：新增 `StructureWriter`（结构树编辑区间反向替换，未编辑部分逐字节保留）、`TemplateLibrary`（3 个内置模板 + 用户 `.tex` 模板）、`StyleManager`（内置 GB/T 7714 / APA 7 / IEEE 样式 + 用户 JSON 配置 + 幂等样式块），并新增「模板与样式…」对话框，套用结果单步进入撤销栈。
- **Word 修订桥接**：新增 `DocxRevisionBridge`，旁车 `RevisionLayer` ↔ Word `w:ins` / `w:del` 片段双向转换，canonical `.tex` 仍不写任何修订宏。
- **工程护栏**：新增 `paper_task`/`paper_csl`/`paper_render`/`paper_convert` 等静态库、12 组新增 ctest 目标（总计 41 项）、许可审计脚本 `tools/license_audit.py`、`THIRD_PARTY_NOTICES.md` 与 Word 黄金语料目录约定。
- **基线修复**：`SourceMap` 文末/隐藏导言区往返稳定性加固；撤销/重做后按磁盘内容清除标题假星号。
- **首次全量编译验证**：全新 `build-verify` 目录基于 Qt 6.8.3（MinGW 13.1.0）构建成功，`ctest` **41/41**（含 28 步 `paper_write_e2e`）。修复编译期 `stderr` 宏冲突、Qt6 `PageBreakPolicy`/`QTextFormat` API、Qt6 `QString::contains(QRegularExpression)` 无 PatternOptions 参数、嵌套类型默认成员初始化、`QSqlError` 不完整类型、`QChar::isAscii`、命令栈单步撤销语义、`QTabBar::tabData`、`QXmlStreamReader::depth` 不存在、静态库链接依赖等；修复测试中 SQLite null 字符串绑定、BibTeX 保护性花括号、表格跨列/规则前缀、公式结构化根节点、缓存部分产物恢复、结构回写区间重叠与 Word 修订解析命名空间等问题。
- **可复现构建**：新增 `tools/bootstrap_and_verify.ps1`，可一键安装工具链、配置、构建并运行 ctest（支持 `-SkipInstall` / `-SkipE2E`）。
- **P6 发布准备**：CI 版本升至 5.6.0；新增 `qa-real/ACCEPTANCE_CHECKLIST.md` 人工验收清单；E2E 增加模板/样式与损耗报告步骤。

> 注意：分页画布是只读渲染视图，编辑仍在单一连续 `QTextDocument` 上完成以保护 SourceMap；像素级 Exact 需 Windows + Microsoft Word COM，Approx 需 LibreOffice，其他环境仅提供 Compat 近似预览。Word 特有域、SmartArt 与 OLE 对象只在 `LossReport` 中声明，不承诺完整复现。

## 5.5.1 可视化删除与引用删除修复（2026-11-29）

修复用户反馈“Word/可视化模式无法删除文字和引用文献”：

- **删除区间 off-by-one**：`DocumentModel::applyProjectionRangeEdit()` 统一处理投影区间；源码删除长度改为 `lastSrc - firstSrc + 1`，右开区间只用于受保护节点相交判定，既不吞字也不误删不可见 LaTeX 外壳。
- **视图→投影映射**：`VisualEditor` 先把折叠视图坐标映射到投影坐标，修复跨芯片选区保护漏洞、含芯片文末删除越界与文末输入越过 `\end{document}`。
- **引用删除**：`NodeEditor::removeNode()` 与节点对话框「删除引用」按钮整条移除 `\cite{...}`；清空 keys 不再生成 `\cite{}`，空引用纳入健康检查。
- **查找替换一致**：单个替换与全部替换统一回写源码并标记为可撤销。
- **验证**：新增 `test_delete_lifecycle`（旧代码 8/8 失败 → 修复后全绿），全量 ctest **29/29**（含 `paper_write_e2e`）；`paper_write_e2e` 模拟中文 546 字论文 27 步，25 PASS / 0 FAIL / 2 SKIP，PDF 编译成功。便携包 `Thesium-5.5.1-portable.zip` SHA-256 `80381546a41f7e4c4d094a16f3d0bbefba5d5554a15bb31ef4a4c5372fa53e06`；问题集合与证据见 `docs/PAPER_WRITE_E2E_REPORT.md`。

## 5.5.0 双用户体验与可视化功能扩展（2026-11-29）

一次性交付，包含五项用户反馈与三项高风险增强：

- **启动不再弹断链模态框**：内置种子文献库（`SeedLibrary`），按 key 幂等补齐 `nature2020`/`zhang2023` 等演示条目且绝不覆盖用户同 key；启动检查改为文献面板内联提示与状态栏 Summary，只有主动点击「检查断链」才弹窗。可通过 `library/seedDemoEntries` 关闭。
- **无黑色控制台窗口**：`qt_add_executable(PaperStudio ... WIN32)`，主程序 PE Subsystem=2（GUI）；命令行验证工具仍为 CUI。
- **可视化编辑双用户 UX**：除 5.4.1 原位输入修复外，新增光标节点常驻提示、右键「在源码中显示」、撤销后状态同步、芯片悬停说明；表格/图片给出「双击改属性 / 右键看源码」引导。
- **全文导航器**：源码与 Word 两壳共用七类分组（标题/引用/公式/图表/标签/断链/编译错误）+ 搜索过滤 + 点击跳转，打开/撤销/插入/版本恢复/编译后统一刷新。
- **可视化功能增强**：查找替换、字数统计、交叉引用、图片尺寸、标题 1–6 级；两端对齐、1.5/2 倍行距、段间距、幂等列表与对齐；真实 cm 标尺、页边距对话框（幂等改写 `\geometry`）、对照窗格入口 repurpose 为当前节点源码对照。
- **高风险三项（带降级）**：受控表格单元格编辑（复杂表格拒绝并回退源码）；文档比较与块级接受/拒绝（结构敏感块禁用自动合并，`.tex` 不写修订标记）；可插拔轻量英文拼写提示（默认关闭，词典缺失静默关闭，只加波浪线不改源码）。
- 新增 `test_v55` 测试目标；全量回归覆盖 5.5.0 新能力。真实分页/WYSIWYG 与完整 track-changes 写入 `docs/ROADMAP.md`。

## 5.4.1 可视化模式编辑修复（2026-11-29）

修复用户反馈「可视化模式中无法编辑」：

- **根因**：受保护节点（引用/公式/opaque 芯片）在投影文本中是多字符标签（如 `[alpha]`、`\par`），而 `QTextDocument` 中只占一个 `U+FFFC`。原位打字时把 `toPlainText()` 直接与投影文本做全量 diff，差异位置必然错位，改动被判为受保护并整体回退；文末光标还被入口检查直接拒绝。
- **修复**：对比前将投影折叠为与 `toPlainText()` 一致的对象占位表示；放宽文末位置检查并补上「文末插入 → 源码末尾」映射；输入法预编辑期间暂停回写，组字提交后统一同步，避免重渲染打断中文输入。
- **回归**：新增 `test_v2_gui` 三个用例（含受保护对象的原位打字、文末输入、中文输入法提交）；全量 ctest **26/26** 通过。
- **发布**：`Thesium-5.4.1-portable.zip`，按既有约定不更新公网与云端 releases。

## 5.4.0 可视化 LaTeX 芯片原位编辑（2026-11-29）

补齐 ADR-0001 中「opaque span 可编辑且无损往返」的承诺：

- **双击编辑原始 LaTeX**：`\par`、`\noindent`、自定义宏、TikZ / verbatim 等原先不可编辑的芯片现可通过双击、右键「编辑节点…」或 F2 打开专用面板，逐字节编辑原始片段并回写源码；表格/图片仍走属性面板，不会被劫持。
- **安全闸门**：`NodeEditor::replaceRaw()` 拒绝空片段、超过 64K 的片段、在片段中插入 `document` 环境，以及未转义且不成对的大括号（verbatim / 注释按原文豁免）；普通文本替换接口对 opaque 仍保持拒绝，避免误转义。
- **单步撤销与无损往返**：编辑经 `applyEdits → DocumentModel::replaceAll` 提交，不触碰 QTextDocument 受保护区与 SourceMap 映射；源码视图、可视化视图与撤销栈保持一致。
- **测试**：`test_v2` / `test_v2_gui` 更新并新增原始片段编辑、非法输入拒绝、Verbatim 原文保留、双击请求与撤销往返场景；全量 ctest **26/26**。
- **发布**：`Thesium-5.4.0-portable.zip`，按 5.3.0 约定**不更新公网发布页与云端 releases**。

## 5.3.0 双界面彻底拆分 + 无损结构转换 + Pandoc Word 互转（2026-11-28）

> **修订（2026-11-29）**：修复教学录屏中发现的导言区插入引用问题。原行为下光标停在文档开头时，`\cite{...}` 会落进导言区并触发 `Missing \begin{document}`。现由 `CitationService::preambleSafeOffset()` 检测光标是否位于 `\begin{document}` 之前（忽略被注释掉的伪环境），自动把插入点移到正文首行；`insertCitation()` 通过 `movedFromPreamble` 通知界面层，主窗口状态栏提示「光标原在导言区，引用已自动插入到正文开头」。新增 `test_bib::testCitationPreambleGuard`（导言区 / 正文 / 无 document 环境 / 注释伪环境 / 导言区已有错误 cite 五类场景），全量 ctest **26/26**；真机验证引用落到正文第 12 行且编译 0 错误 0 警告。包内 exe 已同步，公网与云端 releases 按约定未更新。

按"两套体系完全分开"重做整体架构：

- **两套独立界面**：源码模式改为 TeXstudio 式 IDE（左章节大纲 / 中源码带行号与语法高亮 / 底编译日志与错误列表 / 右共享文献·PDF），可视化模式改为完整 Word 外壳（Ribbon 六页签 + A4 纸张 + 左章节导航 + 真实状态栏）。切换时整窗替换，两套 Shell 常驻不销毁；文献/PDF 面板共用一份随界面移动，翻页缩放状态保留。源码模式不再显示纸张对照。
- **无损结构转换层**：新增 `StructureNode/Tree/Converter/Commands`（纯 Core），在 AstNode 之上建立显式结构树；`toSource(original)` 逐字节恒等，opaque 逃生舱拒绝结构化编辑；标题层级/图片宽/表格列格式/引用 key/可编辑文本均复用 FormatCommands/NodeEditor 回写 LaTeX。与现有 Projection 并存，23 个旧测试零改动。
- **Pandoc 文件互转**：随包携带 `pandoc.exe` 3.6.4（GPL-2.0 独立进程，附许可与源码 URL），文件菜单与 Ribbon 增加「导出 .docx / 从 .docx 导入」；导入产物落为新的 `.tex` 作为唯一真相，含有损提示与失败不覆盖保护。设置页可配置 pandoc 路径（留空自动探测随包/PATH）。
- **切换 UX**：Word 内点击 PDF 做 SyncTeX 反定位时留在 Word 定位高亮，另设「在源码中显示」显式跳转；LaTeX 壳补当前行/自动缩进基础（沿用 SourceEditor），`Ctrl+F` 查找条、编译错误双击定位源码行。
- **测试**：新增 `test_structure`（11）、`test_shell_gui`（7）、`test_pandoc`（6），全量 ctest **26/26**；Pandoc 真实往返冒烟通过；离屏抓帧确认两套界面完全分离。
- **发布**：`Thesium-5.3.0-portable.zip`（含 pandoc 与许可），按约定**不更新公网发布页与云端 releases**。

## 5.2.0 双模式 + Word 式 Ribbon + 高清连续滚动 PDF（2026-11-28）

按真实使用反馈重做编辑界面与 PDF 预览：

- **模式合并为两种**：源码模式 = 源码为主 + 下方可视化纸张页对照（QSplitter 比例可拖、可一键收起）；可视化模式 = A4 纸张页占满编辑区。取消独立「对照分屏」标签，旧配置 `viewMode=2` 自动迁移为源码模式。
- **WPS 式 Ribbon**：六页签（开始/插入/页面/引用/审阅/视图）分组按钮，彻底解决「工具栏按钮多时显示不全」；窄窗口自动把末尾分组折叠进「更多」菜单，任何宽度下全部功能可达。原有 14 类格式动作、表格/图片插入、撤销重做全部迁移，仍无损回写 LaTeX。
- **A4 纸张页**：灰底工作区上居中白色 A4 纸张（96 DPI 下 794×1123）、三层阴影、可切换页边距与标尺；只改容器观感，不动 QTextDocument 字符与 SourceMap 位置映射，受保护对象与双向同步保持不变。
- **PDF 预览**：改为 QScrollArea 连续多页滚动 + 左侧低分辨率缩略图导航 + 页码输入框/跳页按钮；按 `devicePixelRatioF()` 渲染并缓存，文字清晰锐利；Ctrl+滚轮缩放、普通滚轮连续滚动，SyncTeX 点击反定位适配页内坐标。
- **测试**：新增 `test_ribbon_gui`（六页签/objectName/折叠菜单）、`test_paper_page_gui`（纸张映射与格式回写）、`test_pdf_continuous_gui`（多页连续/跳转/缩放/高 DPI），全量 ctest **23/23**。
- **发布**：`Thesium-5.2.0-portable.zip`，公网链接不变。

## 5.1.0 Thesium 品牌更名重打包（2026-11-28 20:06）

沿用版本号 5.1.0，仅替换展示层与包名：

- **更名**：窗口标题、关于页、README、更新托管站点、演示视频与抓帧工具统一为 Thesium；exe 产物 `Thesium.exe`、zip `Thesium-5.1.0-portable.zip`、安装目录 `%LOCALAPPDATA%\Thesium` 同步更名。CMake target 名保留 `PaperStudio` 以兼容构建与 CI；域名、环境变量 `PAPERSTUDIO_*`、qrc alias、ICO/PNG 资产名、服务端标识保留。
- **关于页**：帮助菜单新增「关于 Thesium…」，显示 logo、展示名、版本与 slogan；版本从 `QCoreApplication::applicationVersion()` 派生，不再硬编码。
- **任务栏图标确认**：`qa-real/verify_taskbar_icon.py` 从最终 `build/Thesium.exe` 的 PE 资源提取 7 档图标（16/24/32/48/64/128/256），确认 `RT_ICON(3)` + `RT_GROUP_ICON(14)`，确认图 `qa-real/taskbar_icon_verification.png`；本机 GUI 截图不可用，故为资源级确认而非真机截图。
- **验证**：全量 ctest **20/20**；演示视频重合成（15 场景 / 1596 帧 / 66.5 秒）；包内核对 `Thesium.exe`、无旧 exe、`VERSION.txt=Thesium 5.1.0`、`docs/README.md` 标题 Thesium。
- **发布**：`Thesium-5.1.0-portable.zip`（55,191,013 字节，SHA-256 `ff08870ae3f7e4d3390013b985c54dc4e762741fa19652dad090c2a635bc6ad7`，54 条目）；云端 `releases` id=2 的 SHA/size/URL/notes 已同步（5.0.0 历史保留）；公网链接不变，verify 2/2 PASS、SDK PASS、线上标题/favicon/manifest 核对通过；历史 5.0.0 包仍可下载。首次部署因三个包共 158MB 上传超时，移除已无引用的旧 `PaperStudio-5.1.0` 包（本地与备份保留）后重试成功。

## 5.1.0 可拖拽布局 + Word 式编辑（2026-11-28，已打包并发布公网）

在保持 LaTeX 源码唯一真相的前提下，补齐布局比例控制与 Office 常用编辑能力：

- **布局**：编辑区上下比例可拖拽；新增「源码独占 / 可视化独占 / 对照分屏」三态，一键切换，切换前缓存用户比例、切回时原样恢复；比例与右侧面板宽度写入 `AppConfig`，跨重启保持。编译快捷键改为 `Ctrl+Return`（`Ctrl+B` 让给加粗）。
- **格式回写**：新增 `FormatCommands` 纯函数层，粗体/斜体/下划线、标题层级、字号、字体颜色、对齐、项目/编号列表全部回写 LaTeX 命令；再次点击可取消行内格式；`\textcolor` 自动补 `xcolor` 宏包。
- **格式工具栏**：第二行 `QToolBar#formatToolbar`，含 B/I/U、样式/字号下拉、颜色、对齐、列表、表格/图片插入、撤销重做；按钮态按 canonical 源码回显；`Ctrl+B/I/U`、`Ctrl+1/2/3`、`Ctrl+L/E/R` 仅在可视化视图生效。
- **表格/图片**：新增 `Table`/`Image` 语义节点，插入即生成 `tabular`/`includegraphics` 命令，视图显示受保护芯片，双击属性对话框改列格式/路径/宽度；不可被文字格式误改。
- **状态保持**：`renderProjection(int)` 在重渲染后恢复光标、选区与滚动位置，修复模式切换丢视图光标的问题。
- **验证**：新增 `test_format`、`test_layout`，全量 **20/20** 通过；离屏真实组件抓帧 15 张，PDF 加载成功；主程序离屏启动正常；演示视频已更新（15 场景，66.5 秒）。
- **品牌 Logo（19:47 重打包）**：原创矢量 logo（引用芯片 + Σ 公式，学术蓝/引用蓝/公式紫，扁平极简），SVG 源 + 7 档 PNG + 7 档 ICO；qrc 内嵌窗口/任务栏图标，`appicon.rc` 经 windres 编入 exe 资源（资源管理器/Alt-Tab 显示品牌图标）；窗口标题 v5.0 修正为 v5.1；README、包内文档、更新托管站点 favicon 均接入。
- **发布**：`PaperStudio-5.1.0-portable.zip`（55,187,473 字节，SHA-256 `76f843730af247813386dd11ea002027f5a3b0737788df6dd58c4eeed85835a1`，54 条目，含包内 logo）；云端 `releases` 表 5.1.0 哈希已同步（5.0.0 保留为历史版本）；公网链接不变，客户端 `verify --backend update --download` 2/2 PASS，真实云 SDK 客户端读取 PASS，线上 favicon 200。

## 5.0.0 UI 设计系统 (2026-11-28)

把界面从 Qt 原生默认外观升级为统一的「沉静学术」视觉体系（版本号沿用 5.0.0）：

- **设计系统**：新增 `docs/UI_DESIGN_SYSTEM.md`，定义目标用户、配色/字体/间距/圆角数值与理由、6 态组件规范、WCAG AA 对比度与跨端字体栈。
- **全局主题**：新增内嵌 QSS 主题（`resources/styles/theme.qss` + `src/ui/Theme.cpp`），覆盖菜单栏、工具栏、停靠面板、按钮/输入框/列表/滚动条/Tab 等组件的 normal/hover/pressed/checked/disabled/focus 状态；QSS 与自绘组件共用 `Theme.h` 颜色 token。
- **视觉层级**：「编译 PDF」为全局主按钮，模式切换用蓝色选中态 + 底边框；文献面板按钮分主/强调/次三级；PDF 预览区由系统深灰底改为纸张白。
- **排版**：源码区显式等宽字体栈（含中文回退）；可视化正文 11pt、行距 1.6×、段后 4px；引用/公式/强调/错误语义色跨视图一致。
- 全量测试 18/18 通过；离屏渲染真实组件生成 UI 前后对比截图。

## 5.0.0 修订版 (2026-11-28)

修复首批试用反馈的三个可用性问题（版本号沿用 5.0.0，公网包已更新）：

- **PDF 预览**：新增工具栏（首页/上一页/页码/下一页/末页、缩放 ±、整页/适宽），支持滚轮缩放与左键拖动平移；缩放平移后 SyncTeX 反向定位坐标准确。
- **可视化显示**：`document` 纳入安全环境，整篇论文正文不再被折叠成单个 Opaque 黄色块；导言区宏包/标题/作者等技术命令与环境外壳（`\begin/\end`）在类 Word 视图中隐藏，正文、章节、摘要、公式、引用按语义呈现。
- **类 Word 编辑**：可视化视图由只读浏览器升级为可编辑视图，标题/正文/强调可原位直接打字并实时回写 LaTeX 源码；公式、引用、源码片段仍为受保护对象，双击用专用编辑器修改。源码始终是唯一真相，与源码模式双向同步。
- 新增 `test_v51_visual` 回归测试（完整论文投影、原位编辑往返、导言区折叠），全量测试 18/18 通过。

## 5.0.0 (2026-11-28)

面向论文写作的原生桌面编辑器，源码唯一真相 + LaTeX 编译 + 文献管理 + 实时协作。

**新增**
- 自带协作服务端（Python/aiohttp + SQLite）：房间隔离、token 权限、HTTP 兼容端点、WebSocket 实时广播与增量补发。
- 客户端 WebSocket 实时协作：CRDT 操作广播、presence 在线成员、自动重连与 seq 增量同步；HTTP 轮询保留为降级路径。
- macOS / Linux 构建、测试与打包路径，GitHub Actions 三平台工作流。
- Tectonic 路径跨平台探测与更新安装器多格式支持（.dmg / .AppImage / tar.gz）。

**改进**
- 源码/可视化无损往返、LaTeX 节点受控编辑、BibTeX/Zotero/在线文献检索保持源码唯一真相。
- Tectonic 0.17 中文编译与 SyncTeX 正反向定位；自动更新清单 SHA-256/大小校验。

**已知限制**
- macOS 产物未签名未公证；Linux 仅提供 tar.gz。
- 生产协作需配置 token 与 TLS 反向代理；安装包需外部 Authenticode 证书签名。

## 4.1.0
- 发布就绪工具链：`paperstudio_verify` 联调自检、QA 人工验收清单、CI/Release 工作流、试用指南与反馈模板。

## 4.0.0
- 真实 WebDAV/S3 同步、字符级 CRDT 协作、版本树与三方差异合并、Authenticode 签名流程与自动更新清单。

## 3.0.0
- 版本历史与逐行差异、原生安装包签名脚本、本地同步与协作接口。

## 2.1.0 / 2.0.0 / 1.0.0
- 可视化节点编辑、citation 悬停卡片与断链修复、多项目库隔离、持久化自动保存、MVP 集成与首个正式安装包。
