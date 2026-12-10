# Thesium · 论文专用原生桌面编辑器

<p align="center">
  <img src="resources/icons/paperstudio-256.png" alt="Thesium" width="128">
</p>

> 像 Word 一样写，像 LaTeX 一样排，文献不用离开编辑器。

Windows 优先、Qt 6 C++ 纯原生的论文写作工具。核心特性为**内置参考文献插入**、**TeXstudio 式源码 IDE 与 Word 式可视化界面两套完全独立的编辑体系**（底层共享同一 LaTeX 源码真相与无损双向映射），以及 **Pandoc .tex ↔ .docx 文件互转**（随包携带，复杂格式有损）。项目即普通文件夹，`.tex` / `.bib` 均为真实文件，不锁定用户数据。

## 下载

[![Latest release](https://img.shields.io/github/v/release/Jefed322/thesium?label=%E6%9C%80%E6%96%B0%E7%89%88%E6%9C%AC&color=1D4ED8)](https://github.com/Jefed322/thesium/releases/latest)

**[→ 下载最新便携版（Releases）](https://github.com/Jefed322/thesium/releases/latest)**

免安装绿色包：解压后双击 `Thesium.exe`，无需预装 Qt 或 TeX。已装 TeX Live / MiKTeX 的机器，在「设置 → 编译与引擎」选「外部 XeLaTeX」并点「检测本机…」，即可跳过内置 Tectonic 的首次宏包下载（约 2.8 GB）。未签名包，首次运行 SmartScreen 可能提示「更多信息 → 仍要运行」。

## 当前状态

| 阶段 | 状态 | 说明 |
|---|---|---|
| S0 双模式无损往返验证 | **已完成** | Python 40/40；C++ ctest 通过；报告 `spikes/01.../S0_REPORT.md` |
| S1 嵌套环境解析与新命令 | **已完成** | Python 26/26；嵌套配对修复 + caption/item；报告 `S1_REPORT.md` |
| S2 Tectonic 中文编译 + SyncTeX | **已完成** | Python 11/11；中文 PDF 46KB + 230 SyncTeX 点；报告 `spikes/02.../S2_REPORT.md` |
| S3 文献链路 | **已完成** | Python 43/43（Crossref/arXiv 实测）；C++ `paper_bib` 编译与在线实测通过；报告 `spikes/03.../S3_REPORT.md` |
| C++ 全量编译 | **已通过** | Qt 6.8.3 + MinGW 13.1，`build-verify` 全新构建，ctest 41/41 通过 |
| MVP 集成 | **已完成** | 文献面板 + 编译 + PDF 预览闭环；报告 `MVP_REPORT.md` |
| v6.1.0 EndNote + TeXstudio 综合集成 | **已验证** | EndNote 等价能力（分组/星级/查重/导入导出过滤器/PDF 导入/开放全文/样式管理/GB-T 细节）+ TeXstudio 完整 IDE 能力（AST 高亮/补全/折叠/实时诊断/正则查找/列选多光标/符号面板/命令向导/宏与片段/快捷键映射/引擎配置档案）；全量 ctest 59/59 |
| v6.1.1 预览首面与排版模式修复 | **已验证** | 修复 `QPdfDocument` 0-based 索引导致的 PDF 首面缺失/末页空白；模式更名「代码模式 / 排版模式」；修复排版模式 Office 快捷键、居中对齐、居中后段落重复、选区末字符丢失与撤销/重做；全量 ctest 60/60 |
| v6.1.6 暗色主题 + 命令向导 2.0 | **已发布** | 亮/暗/跟随系统三态主题（设置页即时切换、持久化、全界面覆盖）；命令向导四页签原生融合（表格/图片导入与 LaTeX 转换、公式编辑与结构模板、文献勾选引用），90 个带中文注释的符号；零新增依赖，66/66 测试通过，三平台 CI 全绿 |
| v6.1.5 接入本机 TeX 发行版 | **已验证** | 「外部 XeLaTeX」做成完整方案：设置页/自检窗口一键检测本机 TeX Live 与 MiKTeX 并识别版本、自动多趟编译与 biber/bibtex、`-file-line-error` 行号定位、自检按引擎档案分支（宏包库/输出目录/文献工具）、Tectonic 专属配置按档案联动隐藏；本机 TeX Live 2026 实测中文编译成功；全量 ctest 63/63 |
| v6.1.4 首启引导页与引擎自检 | **已验证** | 首启四选一（新建/打开/模板/示例）+ 最近文件 + 引擎状态，不再自动塞示例文档；编译菜单「引擎自检…」逐项检查引擎/版本/缓存可写性/宏包/网络/磁盘，支持一键修复与预下载宏包；编译前预检引擎缺失直接进自检；全量 ctest 63/63 |
| v6.1.3 实机体验报告第二批 | **已验证** | 命令行/关联打开不再塌成 160×28、模式按钮单一状态源自愈、Ribbon 内容区 96 px 且组内超 6 项折叠、首次编译四阶段进度与取消、宏包缓存/镜像/离线配置、编译菜单补齐（停止/日志/清理/引擎设置）、三种布局各自记住尺寸、install.ps1 写入 `设置→应用` 卸载项与 `.tex` 关联；全量 ctest 61/61 |
| v6.1.2 实机体验报告修复 | **已验证** | 默认布局（编辑器最小 420 px、大纲限宽）、重置布局/专注写作、文件菜单「新建」、编辑菜单剪贴板与查找替换、编译失败区分引擎失败并可复制完整日志、A4 纸张等比缩放、窗口与布局状态持久化、配置目录迁移到 `%APPDATA%\Thesium`、完整三段版本号；全量 ctest 61/61 |
| v1.0 交付 | **已完成** | 悬停卡片 / 断链一键修复 / 设置页 / Windows 安装包；报告 `V1_REPORT.md` |
| v2.0 可视化节点编辑 | **已完成** | 受控文本/属性编辑、节点插入、单步撤销；报告 `V2_REPORT.md` |
| v2.1 悬停/持久化/库隔离 | **已完成** | 可视化 citation 卡片、崩溃恢复、最近文件、项目库隔离；报告 `V21_REPORT.md` |
| v3.0 历史/签名/同步接口 | **已完成** | 版本历史与 diff / 数字签名流程 / 云同步协作接口；报告 `V3_REPORT.md` |
| v4.0 真实后端/协同/版本树/更新 | **已完成** | WebDAV/S3 同步、RGA 协同编辑、版本树与三方合并、正式签名与自动更新；报告 `V4_REPORT.md` |
| v4.1 发布就绪 | **已完成** | 真实联调自检工具、QA 人工验收清单、GitHub Actions CI/发布流水线、试用分发与反馈模板；报告 `V41_REPORT.md` |
| v5.0 协作服务端与跨平台 | **已完成** | Python 协作服务端（HTTP+WebSocket+房间/权限/持久化）、Qt 客户端实时 CRDT 协作、macOS/Linux 构建打包；报告 `V50_REPORT.md` |
| v5.5.1 删除与引用删除修复 | **已完成** | 可视化删除 off-by-one、跨芯片保护、文末插入、引用专用删除入口；ctest 28/28，论文全流程模拟 25 PASS；报告 `docs/PAPER_WRITE_E2E_REPORT.md` |
| v5.6.0 四线并进 + 转换升级 | **已验证** | LaTeX 三栏、任务工作区、CSL/多格式文献、Word 分页/表格/公式/修订、Word→LaTeX 损耗报告、模板与样式管理；ctest 41/41，E2E 28 步；清单 `qa-real/ACCEPTANCE_CHECKLIST.md` |
| v5.7.0 协作服务端治理 | **已验证** | 快照 CAS 与 ops 压缩、presence TTL 清扫、房间配额/归档/指标/审计、token 文件热加载与失败限流；服务端 19/19，全量 ctest 41/41 |
| v6.0.0 写回式 track-changes | **已验证** | `\tsins` / `\tsdel` 修订标记写回 canonical `.tex`，导言区幂等注入宏定义保证编译；类 Word 视图着色显示修订文本、宏壳隐藏；接受/拒绝/撤销单步可撤销；「校对 → 修订标记…」入口；`revision_codec` 13/13 |
| v5.9.3 编辑体验与引用呈现优化 | **已验证** | 源码按控件宽度实时软换行；PDF 载入后强制回到首页顶端；文献面板「更新引用格式」按钮同步全文引用；类 Word 视图隐藏纯排版命令并按当前格式显示 `[1]` / `(作者, 年份)`；全量 ctest 45/45 |
| v5.9.2 全量模板画廊 + 资源镜像热修复 | **已验证** | 内置 30 个高校/简历模板条目，缩略图画廊、搜索/分类、大图预览、来源链接；打开含 `figures/` 等相对素材的 .tex 后，编译准备阶段自动镜像被引用的图片/子文件到 `.paperstudio-build`，Tectonic 预览不再报 `Unable to load picture`；30 份起始稿 XeLaTeX 全部编译通过，全量 ctest 45/45 |
| v5.9.1 标题内图表显示修复 | **已验证** | 标题参数内误插的图片/表格拆成可视化对象，对象块独立成段并消除行距空白；全量 ctest 44/44 |
| v5.9.0 可视化编辑成熟化 | **已验证** | 表格/图片/首行缩进可视化，17 种引用格式（含 GB/T 7714），Word 式右键菜单；全量 ctest 44/44 |
| v5.8.0 客户端投稿与问题中心 | **已验证** | 协作房间面板（rooms/metrics/audit/presence）、投稿 ZIP 导出（预检/匿名/报告）、编译问题中心（筛选/搜索/复制/跳转）；新增 2 组 ctest |

当前已实现：
- `spikes/01-native-editor-sync/python/`：可运行的 S0 验证原型（40 项检查全绿）
- `src/core/`：AstNode / SourceMap / IncrementalParser / DocumentModel / NodeEditor / BiProjectionController / CommandStack / TextDiff（Qt 6 C++）
- `src/editor/`：源码视图（行号+高亮）、可视化视图（受控节点编辑）、opaque 片段渲染
- `src/compile/`、`src/preview/`：Tectonic 调用、SyncTeX 解析、Qt PDF 预览
- `src/bibliography/`：BibTeX 解析、citation key（中文拼音）、本地库去重、LibraryManager 多项目库隔离、Zotero 双路径、在线聚合、引用服务
- `src/task/`、`src/shell/`：任务看板/多文档会话/独立编辑器实例、大纲-源码-PDF 三栏与 SyncTeX 同步、分页画布
- `src/convert/`、`src/render/`：Word 导入损耗报告/不透明宏保护/结构校验、模板与样式管理、Word COM/LibreOffice/自研三档保真复核
- `src/ui/`：文献面板（本地/在线检索、插入引用、入库、断链检查）、citation 悬停卡片、断链修复对话框、节点编辑对话框、版本历史对话框、设置页、QSettings 配置
- `src/sync/`：SyncProvider 抽象 / LocalSyncProvider / SyncManager（离线队列+冲突检测）/ CollaborationProvider 协作接口 / WebSocket 实时协作（快照基线、ack、增量分页、断线重连）
- `src/compile/CompileSession`：源码 + `.bib` → 可编译工程（片段包装、行号偏移映射）
- `src/app/`：v4.0 主窗口（双模式编辑 + 可视化节点编辑 + 文献 dock + PDF dock + 异步编译 + SyncTeX 反定位 + 自动保存/崩溃恢复 + 最近文件 + 项目库切换 + 版本历史 + 同步状态 + 协作轮询 + 更新检查）、`SessionStore` 会话持久化、`VersionStore` 版本树
- `src/sync/`、`src/update/`：WebDAV/S3 同步后端、HTTP 协作、CRDT 操作传输、更新清单检查与校验下载
- `packaging/windows/`：windeployqt 部署 + 安装/卸载脚本 + 正式签名脚本 + 更新清单 + ZIP 分发
- `tests/unit/`：round-trip / SourceMap / S1 / S2 / 文献链路 / MVP / v1.0 / v2.0 / v2.1 / v3.0 / v4.0（WebDAV/S3、CRDT、版本树、更新，含 Widget 交互）单元测试

## 架构原则（不可妥协）

1. **LaTeX 源码是唯一权威真相（canonical）**；AST 仅为语义索引，任何可视化编辑最终都落到源码文本。
2. **未知 LaTeX 结构降级为 opaque 源码片段**，无损往返，不猜测语义。
3. **纯原生自研编辑引擎**：不引入 WebEngine / Electron / CodeMirror / ProseMirror。
4. **许可干净**：禁用 AGPL 与非商用组件；GPL 工具仅以独立进程调用。

## 目录说明

```
src/
  core/         文档模型：AST / SourceMap / 增量解析 / 双向投影 / 命令栈
  editor/       编辑视图：源码视图 / 可视化视图 / opaque 片段渲染
  bibliography/ 文献系统：BibEntry / key 生成 / 本地库 / Zotero / 在线检索
  compile/      编译：Tectonic / 本地引擎 / log 解析 / SyncTeX
  preview/      PDF 预览
  persistence/  项目存储 / 自动保存 / 版本历史 / 导入导出
  extensions/   StorageProvider / SyncEngine / PluginApi（预留接口）
  ui/           大纲 / 文献面板 / 设置
spikes/         技术验证原型（01 = 双模式同步，02 = Tectonic/SyncTeX，03 = 文献链路）
tests/          单元测试 / 集成测试 / round-trip 语料
docs/           架构文档 / 决策记录
```

## 本地构建

需要 Qt 6.5+（Core / Widgets / Pdf / Network / Sql / Concurrent）、CMake 3.25+、C++17 编译器。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Windows 下直接双击构建目录里的 `Thesium.exe` 前，需要把 Qt DLL 与插件部署到同目录，否则会报“找不到 Qt6Gui.dll”：

```powershell
powershell -ExecutionPolicy Bypass -File tools/deploy_qt_runtime.ps1 -BuildDir build
```

### 本机已搭建的工具链（2026-11-28）

- Qt 6.8.3（mingw_64，含 qtpdf）：`D:/Qt/6.8.3/mingw_64`
- MinGW 13.1：`D:/Qt/Tools/mingw1310_64`
- CMake 4.4.5 / Ninja 1.13.2（pip 安装，在 Python Scripts 目录）
- Tectonic 0.17.0 MSVC 版：`tools/tectonic/msvc/tectonic.exe`
- 构建生成器用 **Ninja**（规避 CMake 中文路径与 mingw32-make 的兼容问题）

一键构建与测试：

```bash
export PATH="/d/Qt/6.8.3/mingw_64/bin:/d/Qt/Tools/mingw1310_64/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="D:/Qt/6.8.3/mingw_64" \
  -DCMAKE_CXX_COMPILER="D:/Qt/Tools/mingw1310_64/bin/g++.exe"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure   # 16/16 通过
```

可选：设置 `PAPERSTUDIO_LIVE=1` 运行 `test_bib testOnlineLive` 实测 Crossref 网络链路。

### 不依赖 Qt 的验证原型

```bash
python3 spikes/01-native-editor-sync/python/run_s0.py   # S0 40/40
python3 spikes/01-native-editor-sync/python/run_s1.py   # S1 26/26
python3 spikes/02-tectonic-synctex/python/run_s2.py     # S2 11/11
python3 spikes/03-bibliography/python/run_s3.py         # S3 43/43（含在线 API）
```

S3 原型依赖 `requests`、`pypinyin`（`pip install requests pypinyin`）；C++ 版内置常用中文姓氏拼音表，无外部依赖。

## Windows 安装包

普通用户直接下载 [Releases](https://github.com/Jefed322/thesium/releases/latest) 里的 `Thesium-<版本>-portable.zip` 即可。自行构建打包：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build_package.ps1 -Version 6.1.6
# 解压 Thesium-6.1.6-portable.zip 后（可选，注册文件关联与卸载项）：
powershell -ExecutionPolicy Bypass -File install.ps1
```

产物含 Qt 运行库与 Tectonic，目标机器无需预装 Qt。签名（可选，需 OV/EV 证书 + Windows SDK）：
`build_package.ps1 -CertificatePath <pfx> -CertificatePassword <pwd>`，或用 `-GenerateTestCert` 走自签测试流程。详见 `packaging/windows/README.md`。

### 版本历史 / 签名 / 同步接口（v3.0）

- 「文件 → 保存版本…（Ctrl+Shift+S）」创建不可变版本快照；「版本历史…」查看与当前文档的逐行差异（绿=新增/红=删除）、恢复（走撤销栈）或删除。每文档默认保留最近 50 个版本，与崩溃恢复快照分离。
- 数字签名：`sign.ps1` 用 Authenticode（SHA-256 + RFC3161 时间戳）对 exe/dll 签名并验证；生产需 OV/EV 证书 + Windows SDK，`-GenerateTestCert` 可本机自签测试。
- 云同步/协作接口：`SyncProvider`/`SyncManager`（离线队列 + 乐观锁冲突检测）已用本地目录后端验证；`CollaborationProvider` 为协同编辑预留数据契约。设置页配置「同步目录」，「同步 → 立即同步（Ctrl+Shift+Y）」触发，工具栏显示同步状态。

详见 `V3_REPORT.md`。

### 真实同步 / 协同 / 版本树 / 自动更新（v4.0）

- **同步后端**：设置页可切换本地目录、WebDAV（PROPFIND/GET/PUT + ETag 乐观锁）、S3（AWS Signature V4，兼容 MinIO/自定义端点）。密钥可用 `PAPERSTUDIO_WEBDAV_PASSWORD`、`PAPERSTUDIO_S3_SECRET_KEY`、`PAPERSTUDIO_COLLAB_TOKEN` 环境变量覆盖，避免写入配置。
- **协作编辑**：基于 RGA 字符级 CRDT，支持乱序/并发操作收敛；本地编辑仍以 LaTeX 源码为唯一真相，远端操作并入同一份源码。设置页配置协作服务 URL/令牌/用户，定时器轮询 ops 与 presence。
- **版本树**：版本记录新增 `parents`/`branch`/`isMerge`，支持从任意版本创建分支、查看分支头、三方 diff3 合并；冲突以 `<<<<<<< LOCAL` / `=======` / `>>>>>>> REMOTE` 标记写回源码，可继续人工编辑。
- **签名与更新**：`sign.ps1` 支持证书指纹、PFX、双签名、仅验证、签名清单；无 signtool 时回退 `Set-AuthenticodeSignature`。`generate_update_manifest.ps1` 生成含 SHA-256/大小/下载地址的更新清单，应用内「帮助 → 检查更新」校验后下载并打开安装器。
- 构建：`ctest` **16/16 通过**（新增 4 组 v4 测试：WebDAV/S3、CRDT/HTTP 协作、版本树/合并、自动更新）。

详见 `V4_REPORT.md`。

### 协作服务端与跨平台（v5.0）

- **协作服务端**：`server/`（Python 3 + aiohttp + sqlite3），兼容 v4.0 的 HTTP API，新增 WebSocket
  实时通道（hello 增量、ops 广播、presence 广播、断线清理）。房间即 `docId`，跨房间完全隔离；
  token 权限（readonly 只读 / readwrite 读写）+ SQLite 持久化，重启后 ops/snapshot 与 seq 不丢。
  启动：`python -m server.app --port 8787 --data-dir ./collab-data`，或 `cd server && docker compose up -d`。
- **客户端实时协作**：`src/sync/WebSocketCollaborationProvider.*`（QtWebSockets），指数退避自动重连、
  重连按最后 seq 补增量；设置页协作标签新增「WebSocket 实时协作」开关（关闭则退回 v4.0 HTTP 轮询）。
  主窗口用 CRDT 合并远端 ops 后仍回写 LaTeX 源码，保持源码唯一真相。
- **跨平台**：`MainWindow::resolveTectonicPath()` 按平台选择 `msvc/tectonic.exe` / `bin/tectonic`；
  `UpdateChecker::install()` 支持 `.dmg`/`.AppImage`/`.tar.gz`。`.github/workflows/` 下
  `macos.yml`、`linux.yml` 负责构建+测试+打包；`packaging/macos/`、`packaging/linux/` 提供打包脚本。
  详见 `CROSS_PLATFORM.md`。
- **验证**：C++ `ctest` **17/17**（新增 `test_v5_websocket`）；服务端 `python -m unittest discover -s tests/server` **8/8**；
  真实双客户端 WebSocket 交叉验证（hello / ops 广播 / presence 广播）通过。

详见 `V50_REPORT.md`。

### 发布就绪 / 真实联调 / 试用（v4.1）

- **联调自检工具**：`paperstudio_verify.exe` 直接复用产品代码，对 local / WebDAV / S3 / 更新托管逐项验证
  （ping → put → has → fetch → list → 乐观锁冲突 → remove → 清理），输出文本或 JSON 报告，退出码 0 表示全绿。
  密码/Token 支持环境变量，避免写入命令行历史。详见 `TRIAL_GUIDE.md` 第 4 节。
- **QA 人工验收清单**：`QA_ACCEPTANCE_CHECKLIST.md` 覆盖安装/卸载/升级、双模式往返、引用、编译/SyncTeX、
  版本树、同步、协作、更新与签名，含放行标准（Go/No-Go）和缺陷记录模板。
- **CI/CD**：`.github/workflows/ci.yml`（push/PR 构建 + ctest + 打包 + 更新清单）、
  `.github/workflows/release.yml`（标签触发，签名 + GitHub Release）。签名需配置仓库 Secrets
  `SIGN_CERT_BASE64` / `SIGN_CERT_PASSWORD` / `SIGN_THUMBPRINT`，未配置则产 unsigned 包并标注。
- **试用分发**：`TRIAL_GUIDE.md`（5 分钟上手 + 试用重点 + 隐私说明）、`TRIAL_FEEDBACK_TEMPLATE.md`（反馈模板）。
- 打包脚本现将 `paperstudio_verify.exe`、上述文档与 `V41_REPORT.md` 一并收入 ZIP。

详见 `V41_REPORT.md`。

### 悬停 / 持久化 / 库隔离（v2.1）

- 可视化视图悬停 `\cite{...}` 占位即显示与源码视图相同的文献卡片；断链 key 红色标注。
- 设置页可开关定时自动保存（默认 60 秒）；快照只用于崩溃恢复，不覆盖真实 `.tex`；启动时会提示恢复。
- “文件 → 最近文件”最多保留 10 项；文档未保存时标题带 `*`。
- 默认按项目隔离文献库与检索缓存：`<项目>/.paperstudio/library.bib`、`search-cache.json`；可在设置页切回全局共享。

详见 `V21_REPORT.md`。

### 可视化节点编辑（v2.0）

- 双击节点或按 `F2` 打开节点编辑器；右键可插入同级节点或复制源码片段。
- 可编辑：普通文本、章节标题（含级别）、强调样式、图题、公式内容、environment 名称、citation keys、标签 key、列表项标签。
- opaque/verbatim/引用占位不会进入富文本自由编辑，全部经源码区间替换，支持单步撤销。
- 自 v5.4.0 起，双击 opaque/verbatim 芯片可打开「原始 LaTeX」面板逐字节编辑；空片段、失衡大括号与 document 环境会被拒绝，verbatim/注释原文豁免语法检查。
- 自 v5.4.1 起，普通文本可在纸张页原位直接打字（含中文输入法与文末插入）；含引用/公式/受保护芯片的文档不再因占位符表示不一致而回退输入，所有改动仍逐字回写 LaTeX 源码。

详见 `V2_REPORT.md`。

## 许可

见 `LICENSE` 与 `THIRD_PARTY_LICENSES.md`。
