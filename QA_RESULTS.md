# Thesium 真机验收结果

> 说明：产品对外展示名已更名为 **Thesium**（2026-11-28）；下文历史段落中的 PaperStudio 为更名前名称，保持原样。

> 记录日期：2026-11-28
> 验收方式：在当前 Windows 真机直接运行发布包、编译链路、协作服务端与在线 API；不重跑历史单元测试，仅引用既有结果。
> 判定符号：✅ 通过 / ❌ 失败 / ⚠️ 部分通过 / ⏭ 未执行（原因见备注）

## 0. 测试环境

| 项目 | 记录 |
|---|---|
| 验收人 / 日期 | WorkBuddy 自动化真机验收 / 2026-11-28 |
| OS 版本 | Windows 10 Home China，build 26200 |
| CPU / 内存 | 11th Gen Intel Core i7-11370H @ 3.30GHz / 16 GB |
| 安装方式 | `PaperStudio-5.0.0-portable.zip` 解压目录直接运行 |
| 应用版本 | `VERSION.txt` = `PaperStudio 5.0.0`；标题 `PaperStudio · 论文编辑器 (v5.0)` |
| Tectonic | 便携包内 `tools/tectonic/msvc/tectonic.exe`，版本 0.17.0 |
| Qt 运行库 | Qt 6.8.3（随包，含 `Qt6WebSockets.dll`） |
| 代码签名 | **无**：`Get-AuthenticodeSignature` 返回 `NotSigned` |
| 网络环境 | 直连；Crossref / OpenAlex / PubMed / arXiv API 可达 |

---

## 1. 安装包完整性与真机启动

| # | 验收项 | 结果 | 证据 / 备注 |
|---|---|---|---|
| 1.1 | ZIP SHA-256 与 `update-manifest.json` 一致 | ✅ | 实测 `03ec9d8271241092474abb61e24d0ca08ba51925fb29ad2d24b955eabb26f545`，清单同值 |
| 1.2 | 包大小与清单一致 | ✅ | 54,562,469 bytes |
| 1.3 | 关键文件齐全 | ✅ | 51 条目；含 `PaperStudio.exe`、`paperstudio_verify.exe`、`tools/tectonic/msvc/tectonic.exe`、`Qt6WebSockets.dll`、`docs/V50_REPORT.md` |
| 1.4 | 真机启动 | ✅ | 进程存在、`Responding=True`，主窗口标题 `PaperStudio · 论文编辑器 (v5.0)` |
| 1.5 | 数字签名 | ⚠️ | 公网包未签名；本机测试证书已端到端验证签名流程（29 文件 + DigiCert RFC3161 时间戳 + `signed-files.json`），但自签证书不受信任（`Status=UnknownError`），不满足生产放行 |

## 2. 编译与 SyncTeX（QA 清单第 4 节）

| # | 验收项 | 结果 | 证据 / 备注 |
|---|---|---|---|
| 2.1 | 中文 `ctexart` 文档编译 | ✅ | Tectonic 0.17.0 `--synctex --outdir out main.tex`，退出码 0，生成 `main.pdf` 46,790 bytes / 2 页 |
| 2.2 | 中文、公式、引用渲染 | ✅ | PDF 文本提取包含「PaperStudio」「中文」「引言」「数学公式」「参考文献」「Knuth」「Lamport」「E = mc」；引用编号为 `[1] [2]` |
| 2.3 | SyncTeX 文件生成 | ✅ | `main.synctex.gz` 解压后 9,976 bytes，含 `SyncTeX Version:1`、66 条 `Input:`、1 条 `Output:` |
| 2.4 | Error case / 双向点击定位（GUI 人工项） | ⏭ | 需真人在 PDF 预览中 Ctrl+点击；本轮未做 GUI 交互验收 |

## 3. 协作服务端真机双客户端（QA 清单第 7 节）

使用**真实 aiohttp 服务端 + 真实 token 权限 + 两个真实 WebSocket 客户端**，脚本见 `qa-real/collab_e2e.py`，12/12 通过：

| # | 验收项 | 结果 | 证据 |
|---|---|---|---|
| 3.1 | 服务健康检查 | ✅ | `{"status":"ok","version":"5.0.0"}` |
| 3.2 | 无 token 访问被拒 | ✅ | HTTP 401 |
| 3.3 | alice(readwrite) WS hello | ✅ | `seq=0` |
| 3.4 | bob(readonly) WS hello | ✅ | `seq=0` |
| 3.5 | carol(other-room) WS hello | ✅ | 房间隔离前置 |
| 3.6 | readonly token 写操作被拒 | ✅ | `{"type":"error","error":"read-only token"}` |
| 3.7 | ops 广播给同房间 | ✅ | alice 提交 2 ops，bob 收到 `from=alice, seq=2` |
| 3.8 | 跨房间隔离 | ✅ | carol 未收到 qa-room 广播（0.8s 超时窗口） |
| 3.9 | presence 广播 | ✅ | bob 收到 `presence=['alice']` |
| 3.10 | 重连后 seq 保持 | ✅ | `seq=2` |
| 3.11 | 增量补发 | ✅ | `since=0` 重放 `op-e2e-1`、`op-e2e-2` |
| 3.12 | 服务重启后 ops 持久化 | ✅ | SQLite 保留，`seq=2` |

> 说明：本轮使用本地 token 配置模拟真实账号体系，验证了鉴权与隔离逻辑；**公网部署的 TLS/WSS 与真实用户账号尚未验收**。

## 4. 在线文献真实网络（QA 清单第 3 节）

| # | 验收项 | 结果 | 证据 / 备注 |
|---|---|---|---|
| 4.1 | Crossref API | ✅ | HTTP 200，3 条记录，DOI 非空 |
| 4.2 | arXiv API | ✅ | HTTP 200，3 条 entry，标题有效（本机 Python 缺 CA 根证书，需关闭验证才通；服务端本身正常，Qt 走系统证书不受影响） |
| 4.3 | OpenAlex API | ✅ | HTTP 200，3 条结果，标题有效 |
| 4.4 | PubMed E-utilities | ✅ | esearch/esummary 均 200，3 条 PMID，标题有效 |
| 4.5 | Qt 客户端真实网络链路 | ✅ | `PAPERSTUDIO_LIVE=1 ctest -R bib -V`：`testOnlineLive` **PASS**，10 passed / 0 skipped |
| 4.6 | Zotero 真实账号同步 | ⏭ | 需要用户 Zotero API Key / BBT 数据库；本轮仅本地 fixture 测试 |

## 4b. 本地同步后端、全量回归与失败路径

| # | 验收项 | 结果 | 证据 / 备注 |
|---|---|---|---|
| 4b.1 | 本地目录同步后端端到端 | ✅ | `paperstudio_verify.exe --backend local --dir qa-real/sync-root --json`：9/9 PASS（ping/put/has/fetch/list/乐观写/冲突拒绝/remove/删除确认），`failed=0` |
| 4b.2 | WebDAV 缺凭据处理 | ✅ | 工具输出中文参数错误「webdav 后端需要 --url 或 PAPERSTUDIO_WEBDAV_URL」，退出不崩溃 |
| 4b.3 | S3 缺凭据处理 | ✅ | 工具输出「s3 后端需要 endpoint/bucket/access-key/secret-key」，退出不崩溃 |
| 4b.4 | 更新 URL 为占位时的失败路径 | ⚠️ | `example.com` 清单读取失败，工具优雅跳过下载并输出 JSON；说明错误路径可用，但真实下载校验尚未执行 |
| 4b.5 | 全量 C++ 回归（真机复跑） | ✅ | `ctest --output-on-failure`：**17/17 通过**，6.33 秒 |
| 4b.6 | 协作服务端单测（真机复跑） | ✅ | `python -m unittest discover -s tests/server -v`：**8/8 OK** |

## 4c. P0/P1/P2 发布准备（本轮补充）

| # | 事项 | 结果 | 证据 / 备注 |
|---|---|---|---|
| 4c.1 | 自动更新链路真实验证 | ✅ | 本地 HTTP 托管真实 54 MB ZIP + manifest：`verify --backend update --download --json` **2/2 PASS**，SHA-256 校验通过；错误 SHA-256 manifest 正确拒绝（退出码 1）。脚本 `qa-real/prepare_update_host.py` |
| 4c.2 | CI 发布阻断修复 | ✅ | `ci.yml` / `release.yml` 原缺 `qtwebsockets` 模块且版本号仍为 4.1.0，会导致 v5.0 发布构建失败；已补齐并改 5.0.0，四个 workflow YAML 均解析通过 |
| 4c.3 | 一键验收/签名工具 | ✅ | `qa-real/verify_sync_backend.py`（WebDAV/S3 环境变量驱动）、`qa-real/sign_release.ps1`（PFX 环境变量驱动 + VerifyOnly）、`server/deploy/Caddyfile`（TLS/WSS 反代） |
| 4c.4 | 发布资产 | ✅ | `CHANGELOG.md`、`packaging/windows/SHA256SUMS.txt`、`qa-real/build_release_assets.py`；清单与 ZIP 哈希/大小一致 |
| 4c.5 | 公网更新托管 | ✅ | 用户授权后已发布：`https://paperstudio-update.app.workbuddy.host/?sharecode=JAAA4BLPGV`；真实网络 `verify --backend update --manifest-url <public>/update-manifest.json?sharecode=... --download` **2/2 PASS**（54 MB 下载 + SHA-256 校验）；本地与公网 manifest 的 downloadUrl/sha256 一致 |

## 5. 仍需外部条件的验收项

| 项 | 状态 | 缺失条件 |
|---|---|---|
| 5.1 WebDAV 真实服务端（Nextcloud/ownCloud） | ⏭ | 真实 URL、账号、密码/app password；`paperstudio_verify.exe --backend webdav` 未运行 |
| 5.2 S3/MinIO 真实后端 | ⏭ | endpoint、bucket、access key、secret key、region/path-style；本机无 Docker，无法起本地 MinIO 替代 |
| 5.3 自动更新真实托管 | ✅ | 已公网发布并通过真实下载+SHA-256 校验，见 4c.5；`packaging/windows/update-manifest.json` 已同步为公网 URL |
| 5.4 生产代码签名与时间戳 | ❌ | 需 Authenticode 证书（PFX + 密码）或仓库 CI Secrets `SIGN_CERT_*`；当前包未签名 |
| 5.5 macOS / Linux 实机 | ⏭ | 需对应机器；本机仅 Windows + MinGW，产物由 CI 生成 |
| 5.6 公网协作服务与真实用户 | ⏭ | 需部署服务器、TLS 域名、正式 token 配置，以及 2～3 名真实用户并发编辑 |
| 5.7 GUI 人工清单（安装/卸载/双模式切换/悬停卡片/断链修复等） | ⏭ | 需真人按 `QA_ACCEPTANCE_CHECKLIST.md` 第 1～6、8 节逐项点击；本轮为自动化真机验收 |

---

## 6. Go / No-Go 结论

**当前结论：No-Go（不可作为正式版发布），可作为试用版分发。** 最终判定已固化到 `RELEASE_DECISION.md`（正式版 No-Go / 试用版 Go），并在其中列出每个缺口的解除动作与所需输入。

已满足：
- 安装包哈希与清单一致、真机可启动；
- 中文 LaTeX + Tectonic 编译与 SyncTeX 真实通过；
- 协作服务端在真机以 token 鉴权完成双客户端实时收敛、房间隔离、持久化；
- 四个在线文献 API 与 Qt 客户端真实网络链路通过；
- 本地同步后端 9/9、全量 C++ 17/17、服务端单测 8/8 真机复跑全绿；
- 缺凭据与占位 URL 的失败路径给出可读提示，不崩溃；
- 自动更新下载 + SHA-256 校验链路在本地真实 HTTP 托管下通过，错误哈希正确拒绝；
- CI 发布流程的 `qtwebsockets` 缺失与版本号陈旧两项阻断已修复；
- 自动更新清单已公网发布，真实网络下载 54 MB 发布包并通过 SHA-256 校验，本地与线上清单一致。

阻断项：
1. 无**有效可信**签名（自签流程已验证，但证书不受信任；放行标准第 5 条）；
2. WebDAV / S3 至少一个真实后端未全绿（放行标准第 2 条）；
3. ~~更新 URL 为占位~~ — **已解除**：公网托管已发布并真实下载校验通过；
4. macOS / Linux 未在实机验收；
5. GUI 人工清单与真实用户试用反馈未回收。

## 7. 需要提供的信息（用于继续真实账号验收）

1. **WebDAV**：服务类型（Nextcloud/ownCloud/其他）、URL、用户名、密码或 app password；建议直接写入环境变量 `PAPERSTUDIO_WEBDAV_PASSWORD`，不要把明文发在聊天里。
2. **S3/MinIO**：endpoint、bucket、access key、secret key、region、是否 path-style；secret 建议写入环境变量 `PAPERSTUDIO_S3_SECRET_KEY`。
3. ~~**自动更新**~~ — 已完成：公网托管已发布，无需再提供。
4. **代码签名**：Authenticode PFX 文件路径与密码（或在 GitHub 仓库配置 `SIGN_CERT_*` Secrets 后提供 CI 运行链接）。
5. **公网协作**：服务器地址、TLS 域名、正式 token 配置；以及至少 2 名协作试用者。
6. **macOS / Linux**：可访问的机器（或 CI 运行权限与日志）。

## 8. 布局比例与 Word 式编辑验收（2026-11-28）

- 编译：`PaperStudio`、`demo_capture2`、`test_format`、`test_layout` 均通过，零警告。
- 单元测试：全量 **20/20 通过**（原 18 项 + 新增 format/layout）。
- 离屏抓帧：15 帧全部 `ok=1`，PDF 加载成功；新增「拖拽比例」「格式工具栏」「图片芯片」三帧，截图见 `qa-real/feature_frames/` 与 `qa-real/feature_highlights.png`。
- 主程序：`QT_QPA_PLATFORM=offscreen` 启动后进程存活，无异常日志。
- 演示视频：`qa-real/video/PaperStudio_写论文全过程.mp4` 已重合成，15 场景 / 1596 帧 / 66.5 秒 / 1600×1084。
- 打包发布（2026-11-28 19:26）：版本号统一升 5.1.0（CMake/main.py 脚本/CMakeLists）；`PaperStudio-5.1.0-portable.zip` 55,116,017 字节，SHA-256 `8d4bba15d8f129c51321d73221171181674821b61e685ab477503353d9c3f721`，52 条目，清单与包一致、SHA256SUMS 已重生成。
- 云端与公网：云数据库 `releases` 表插入 5.1.0（id=2, is_latest=true），5.0.0 置为 false 并保留可下载；复用 appId 重新部署，链接保持 `https://paperstudio-update.app.workbuddy.host/?sharecode=JAAA4BLPGV`；线上页面源码云配置完整、无残留占位符，线上 manifest 版本/哈希/大小/URL 与本地一致。
- 端到端：`paperstudio_verify.exe --backend update --manifest-url <公网>/update-manifest.json?sharecode=... --download --json` **2/2 PASS**（读取清单 + 55MB 下载 SHA-256 校验）；真实云 SDK 客户端读取 `releases` PASS（最新版本 5.1.0，历史 2 条）。
- 品牌 Logo 验收（2026-11-28 19:47）：`tools/export_logo.py` 生成 2 SVG + 7 PNG + 7 档 ICO，`--verify` 全过（尺寸/RGBA/透明角/ICO 目录/色值 token）；`test_v51_visual::appIconResourcesAvailable` 断言 6 档 qrc 图标均存在且非 null；PE 资源段确认 `RT_ICON(3)` + `RT_GROUP_ICON(14)` 与 7 张 PNG 已编入 exe；全量 ctest 保持 20/20。
- Logo 重打包发布：沿用 5.1.0，新 SHA `76f843730af247813386dd11ea002027f5a3b0737788df6dd58c4eeed85835a1` / 55,187,473 字节 / 54 条目（含 `docs/resources/icons/paperstudio-256.png`）；云端 releases 5.1.0 哈希已同步，重新部署后公网 verify 2/2 PASS、真实 SDK 读取 PASS、线上 favicon.ico/favicon.png 均 200、线上 manifest 与本地一致。
- 任务栏图标确认（资源级，2026-11-28）：`qa-real/verify_taskbar_icon.py` 从最终 `build/Thesium.exe` 的 PE 资源提取 7 档图标（16/24/32/48/64/128/256），确认 `RT_ICON(3)` 7 档 + `RT_GROUP_ICON(14)` 1 组，与 qrc 六档、ICO 七档一致；确认图 `qa-real/taskbar_icon_verification.png`（含 16px 放大与完整证据链）。**说明**：本机 GUI 截图服务不可用、离屏不渲染窗口装饰，故为资源级确认而非真机任务栏截图。
- 品牌更名与公网更新（2026-11-28 20:06）：沿用 5.1.0 改展示名与包名为 Thesium；新包 `Thesium-5.1.0-portable.zip` 55,191,013 字节 / SHA `ff08870ae3f7e4d3390013b985c54dc4e762741fa19652dad090c2a635bc6ad7` / 54 条目；云端 releases id=2 同步；公网 verify 2/2 PASS、SDK PASS、线上标题 Thesium 且 favicon/manifest 正确；历史 5.0.0 包 200。
- v5.2.0 界面改造与发布（2026-11-28 21:30）：两模式合并（源码含可视化对照 / A4 纸张 Word 编辑）、WPS 式六页签 Ribbon 与窄窗口折叠、96 DPI 纸张页容器、PDF 按 DPR 高清渲染 + 连续多页 + 缩略图与页码导航；全量 ctest **23/23**（新增 ribbon_gui / paper_page_gui / pdf_continuous_gui）。离线抓帧 15 张确认纸张页与高清 PDF 观感。包 `Thesium-5.2.0-portable.zip` 56,041,403 字节 / SHA `b935ffebda6af529c54c04781983cb5198313abf3a8c0b70e2188c9c8e82b605` / 54 条目；云端 releases 5.2.0 为 latest，5.1.0 转历史；公网 verify 2/2 PASS、线上 manifest/favicon/历史包 200。
- v5.3.0 双界面拆分 + 结构转换 + Pandoc 互转（2026-11-28 23:15）：源码改为 TeXstudio 式 IDE、可视化改为完整 Word 外壳，切换整窗替换、共享文献/PDF dock；新增无损结构转换层（toSource 恒等 + opaque 逃生舱）、Pandoc .tex/.docx 互转（随包 pandoc 3.6.4 + 许可，导入落 .tex 唯一真相）；全量 ctest **26/26**（新增 structure/shell_gui/pandoc 共 24 例）；Pandoc 真实往返冒烟通过；离屏抓帧 15 张确认两界面完全分离。包 `Thesium-5.3.0-portable.zip` 含 pandoc；按约定不更新公网与云端 releases。
- 未覆盖：真机人工拖拽手感与鼠标交互走查；正式代码签名证书仍缺失（当前为未签名试用版，沿用 RELEASE_DECISION.md 的 No-Go 判定）。

## 9. 5.3.0 双界面真机切换走查（2026-11-29）

- 环境：Windows 隔离桌面 1600×900，直接运行 `Thesium-5.3.0-portable/Thesium.exe`；测试文档 `qa-real/gui/paper_demo.tex`（20 节点 / 849 字符）。
- 启动与载入：✅ 主窗口标题 `Thesium - paper_demo.tex`，源码模式可见行号编辑器、左侧章节大纲、下方编译日志、右侧文献/PDF dock。
- 源码 → 可视化：✅ 整窗替换为 Word 外壳，Ribbon 六个页签（开始/插入/页面/引用/审阅/视图）、A4 纸张页、章节导航与文献/PDF dock 均完整出现；无空白区、无报错弹窗。
- 连续往返切换：✅ 源码→可视化→源码→可视化→源码共 5 次，目标界面每次都完整呈现；文档字符数始终保持 849、节点数 20，无内容丢失或崩溃。
- 切换响应：GUI 操作序列中每次点击后目标界面即时呈现，无等待或卡死步骤。
- 修复项：源码模式状态栏原显示「源码模式（含可视化对照）」，但 5.3 已拆除对照窗格；已改为「源码模式」，增量编译通过，便携版 exe 已同步更新，真机复核通过。
- 观察项（非切换故障）：① 启动恢复文档时弹出模态「引用断链」提示（nature2020、zhang2023 未在本地库找到），需点 OK 后才能操作；② 可视化模式中 `\par`、`\noindent`、`$\beta$` 等未解析 LaTeX 片段以高亮 opaque 芯片显示，属结构转换层设计；③ 打开文档后状态栏可能短暂显示「引用健康」信息而覆盖模式文案，切换模式后恢复。
- 交付包刷新：修复后重新生成 `Thesium-5.3.0-portable.zip`，96,411,290 字节 / SHA-256 `1194921319a58baefaed896468e7d71be8a0351590e0b9736167bf38aa45367e` / 58 条目；该包随后被第 10 节的导言区修复再次覆盖；按约定不更新公网与云端 releases。

## 10. 导言区插入引用修复验证（2026-11-29 17:20）

- 问题来源：EV 录屏教学演示中，光标默认停在文档开头时点击「插入引用」，`\cite{...}` 被写入导言区导致 `Missing \begin{document}` 编译失败。
- 修复：`CitationService::preambleSafeOffset()` 找到第一个未被注释的 `\begin{document}`，光标在其之前时自动移动到正文首行（跳过空行和整行注释）；`insertCitation()` 输出 `movedFromPreamble`，`MainWindow::onCitationKeysRequested()` 据此在状态栏给出明确提示。未找到 document 环境时保持原行为，不干扰片段文档。
- 单元测试：`test_bib::testCitationPreambleGuard` 覆盖导言区插入、正文插入不调整、无 document 环境、注释中的伪 `\begin{document}`、导言区已有错误 cite 不合并五类场景；全量 ctest **26/26** 通过。
- 真机验证：隔离桌面 1600×900 运行更新后的便携版，打开 `qa-real/teaching/demo.tex`，光标停在第 1 行导言区直接插入 `lengchunmei2027`：
  - ✅ 第 1 行仍为 `\documentclass[UTF8,a4paper,12pt]{ctexart}`，未被污染；
  - ✅ `\cite{lengchunmei2027}` 出现在第 12 行，位于第 11 行 `\begin{document}` 之后；
  - ✅ 状态栏显示「光标原在导言区，引用已自动插入到正文开头（\begin{document} 后）」；
  - ✅ 点击「编译 PDF」后 0 错误 / 0 警告 / 4200 ms，PDF 预览 3 页中文论文正常显示。
- 素材完整性：验收未写回演示稿源文件（`demo.tex` 与 `references.bib` 未改动），原始教学视频保留。
- 交付：便携版 exe 已同步并重新打包，`Thesium-5.3.0-portable.zip` 96,414,751 字节 / SHA-256 `4f0da8e389517d9d87bba29f82de44f6b091aff9a966d93ff09ddc05c66f50d5` / 58 条目（含 pandoc 与许可，exe 61,995,789 字节）；公网与云端 releases 按约定未更新。

## 11. 5.4.0 可视化 LaTeX 芯片原位编辑验收（2026-11-29）

- 需求：落实 ADR-0001「opaque span 可编辑且无损往返」，允许在 Word 界面直接修改 `\par`、`\noindent`、自定义宏、TikZ / verbatim 等原先不可编辑的芯片。
- 实现：`NodeCapability` 新增 raw 编辑字段；`NodeEditor::replaceRaw()` 逐字节替换整段原始 LaTeX，拒绝空片段、>64K、片段内 `document` 环境与失衡大括号（verbatim / 注释豁免）；`NodeEditDialog` 增加「原始 LaTeX」面板（objectName=`rawLatexEdit`）、实时源码预览与非法输入拦截；VisualEditor 双击 / 右键 / F2 与 MainWindow 编辑入口放行 `rawEditable`。表格 / 图片继续走属性面板，不受影响。
- 单元测试：`test_v2::opaque_raw_editable` 验证原始文本读取、普通文本替换仍拒绝、`\mystery{a,b}` → `\noindent` 替换与撤销/重做；`test_v2::opaque_raw_replace_rejects_invalid` 验证空片段、失衡大括号、document 环境被拒与 Verbatim 原文豁免。
- GUI 测试：`test_v2_gui::opaqueDoubleClickOpensRawEditor` 在真实 Widget 上双击 opaque 芯片，确认发出 `editRequested(nodeId)` 且无「不可编辑」提示；对话框预填原文、改为 `\noindent` 后提交并撤销恢复。
- 全量回归：`ctest --output-on-failure` **26/26 通过**（8.96 秒），主程序与全部测试目标重新编译无错误。
- 冒烟：便携版 `stage/Thesium/Thesium.exe` 在 `QT_QPA_PLATFORM=offscreen` 下持续运行 8 秒无崩溃、无异常输出（超时退出码 124 为预期）。
- 交付：版本升至 5.4.0（`CMakeLists.txt` 与 `src/app/main.cpp`），`Thesium-5.4.0-portable.zip` 96,427,521 字节 / SHA-256 `2380b8b0aff5e26e9372009fd22746a7e2841a84503a5192e297e04828d99420` / 58 条目，内含 `VERSION.txt=Thesium 5.4.0`、pandoc 与许可；**公网与云端 releases 按既有约定未更新**（仍为 5.2.0）。
- 真机鼠标与截图核验见第 12 节；正式代码签名证书仍缺失，沿用 `RELEASE_DECISION.md` 的正式版 No-Go / 试用版 Go 判定。

## 12. 5.4.0 真机鼠标手感与截图核验（2026-11-29 18:08–18:16）

- 环境：Windows 隔离桌面 1600×900，直接运行 `packaging/windows/stage/Thesium/Thesium.exe`（5.4.0 便携版 stage）；测试文档 `qa-real/gui/chip_edit_demo.tex`（由 `paper_demo.tex` 复制，1509 字节）。全程仅操作 Thesium 窗口，未触碰任务栏/开始菜单/桌面图标。
- 启动与载入：✅ 关闭启动时的「引用断链」模态提示后，主窗口标题为 `Thesium - chip_edit_demo.tex`；通过应用内 Ctrl+O 加载文档，切换到「可视化模式」，Ribbon 六页签、A4 纸张页、右侧文献/PDF 面板完整呈现，无空白区或报错弹窗。
- 芯片可见性：✅ 截图确认摘要后关键词行出现相邻黄色芯片 `\par` 与 `\noindent`；状态栏显示「节点：opaque · opaque-92 · 源码 469–473 · 原样片段：双击可编辑原始 LaTeX，按原文逐字节回写（单步可撤销）」。
- 双击手感：✅ 鼠标双击左侧 `\par` 芯片即时弹出「编辑节点 · opaque」对话框，无等待、无错位命中；对话框含「原始 LaTeX」分组、安全提示文案与预填值 `\par`，下方同步显示旧/新片段与源码预览。
- 提交结果：✅ 文本框改为 `\bigskip` 后点击 OK，纸张页芯片即时由 `\par` 变为 `\bigskip`，状态栏显示「已更新节点（1 项源码变更，可撤销）」，标题栏出现未保存星号。
- 撤销结果：✅ 点击 Ribbon「撤销」后芯片恢复为 `\par`。观察项（非本功能故障）：撤销后标题栏星号未清除，属既有脏标记行为，本轮未改。
- 安全闸门真机验证：✅ 再次双击 `\par`，输入 `\textbf{未闭合`（失衡大括号）后，预览区显示「无法提交：大括号不匹配，已阻止提交；请检查 \{ 与 \} 是否成对。」，OK 按钮置灰；点击 Cancel 后芯片仍为 `\par`。
- 素材完整性：✅ 关闭应用后 `paper_demo.tex` 与 `chip_edit_demo.tex` 均为 1509 字节、SHA-256 `a2144027a2d375c0d5806ab3e7ddb003e6ff017ad0250864e252898aa065bf30`，走查未写回源文件；隔离桌面会话已释放。
- 结论：真机鼠标交互与截图核验通过；此前「未覆盖人工手感与截图」的缺口已关闭。正式代码签名与公网发布仍按既有约定不变。

## 13. 5.4.1 可视化模式编辑修复与主机验证（2026-11-29 18:29–18:55）

- 问题：用户反馈「这一版在可视化模式中无法编辑」。排查确认并非芯片编辑（5.4.0 已验证），而是**普通文本原位输入**被整体回退：投影文本中受保护节点是多字符标签（如 `[alpha]`、`\par`），`QTextDocument` 中只有 1 个 `U+FFFC`，`onContentsChanged()` 直接拿 `toPlainText()` 与投影文本做全量 diff，差异位置必然错位，被判为受保护对象后回退；文末光标还被入口 `viewPos >= m_projToView.size()` 直接拒绝。中文输入法预编辑期间也会被重渲染打断。
- 修复（`src/editor/VisualEditor.cpp/.h`）：对比前将投影折叠为与 `toPlainText()` 一致的占位表示；放宽文末位置检查并补「文末插入 → 源码末尾」映射；输入法预编辑期间暂停回写、组字结束后统一同步。版本升至 5.4.1。
- 回归：新增 `test_v2_gui` 三个用例（含受保护对象原位打字、文末输入、中文输入法提交），全量 ctest **26/26 通过**。
- 真机验证（隔离桌面 1600×900，运行 5.4.1 stage 的 `Thesium.exe`，文档 `qa-real/gui/chip_edit_demo.tex`）：
  - ✅ 关闭「引用断链」提示后打开文档，可视化模式 Ribbon / A4 纸张 / 文献面板完整；关键词行可见 `\par`、`\noindent` 黄色芯片。
  - ✅ 正文原位输入 `ABC` 即时显示于「引言」段落，无回退。
  - ✅ 中文「测试」输入后正常显示于正文，无乱码或报错。
  - ✅ Ctrl+End 到文末输入 `XYZ`，文末新增独立一行并保留。
  - ✅ 双击 `\par` 仍弹出「编辑节点 · opaque」与「原始 LaTeX」面板，预填 `\par`；Cancel 不改变内容。
  - ✅ 切到源码模式，`ABC`、`测试`、`XYZ` 均写入 `.tex`，`\par\noindent` 原样保留。
- 素材完整性：GUI 自动化误触一次保存；已用 `paper_demo.tex` 还原 `chip_edit_demo.tex`，两者均 1509 字节、SHA-256 `a2144027a2d375c0d5806ab3e7ddb003e6ff017ad0250864e252898aa065bf30`；隔离桌面已释放。
- 交付：功能清单与复现步骤见 `FEATURE_LIST_AND_VERIFICATION.md`；`Thesium-5.4.1-portable.zip` 96,446,064 字节 / SHA-256 `2386be6c036380871cd33495eee664d6998ec2a27c76e16444819b005ed1ba25` / 58 条目，`VERSION.txt=Thesium 5.4.1`，含 pandoc 与许可。公网与云端 releases 按既有约定未更新。


## 14. 5.5.0 五项反馈与高风险能力验收（2026-11-29 20:12–21:05）

- 构建地基：`qt_add_executable(PaperStudio ... WIN32)`，最终 exe PE Subsystem=2（Windows GUI）；`paperstudio_verify.exe` / `demo_capture2.exe` 仍为 CUI。版本升 5.5.0。
- 断链：新增 `SeedLibrary`，按 key 幂等补齐、`library/seedDemoEntries` 可关；启动检查不再弹模态，只有主动「检查断链」才弹窗。用户数据同 key 绝不覆盖。
- 编辑 UX：光标节点常驻提示、右键「在源码中显示」、撤销后状态同步、芯片悬停说明；修复 Ribbon「编辑节点…」在芯片右侧命中后一个文本节点的问题。
- 导航器：七类分组 + 搜索过滤 + 断链/编译错误跳转；打开/撤销/插入/版本恢复/编译后统一刷新。
- 功能增强：查找替换、字数统计、交叉引用、图片尺寸、标题 1–6、两端对齐/行距/段间距、幂等列表与对齐、真实 cm 标尺、页边距对话框（幂等改写 `\geometry`）、对照窗格入口 repurpose。
- 高风险三项（各自带配置开关与降级）：表格单元格编辑拒绝复杂表格；文档比较结构敏感块禁止自动接受；拼写提示默认关闭、词典缺失静默关闭且只加波浪线。
- 回归：新增 `test_v55`（9/9），全量 ctest **27/27 通过**。
- 真机验证（隔离桌面 1600×900，运行 5.5.0 stage `Thesium.exe`，文档 `qa-real/gui/v55_demo.tex`）：
  - ✅ 启动无黑色控制台窗口、无「引用断链」模态弹窗；文献面板直接显示 `nature2020`、`zhang2023` 种子条目。
  - ✅ 可视化模式 Ribbon / A4 纸张完整；「两端对齐」「1.5 倍行距」「2 倍行距」「段间距…」「查找替换」按钮可见；状态栏字数统计有效。
  - ✅ 左侧导航器不再空白：可见标题（引言/结论）、引用 `[nature2020,zhang2023]`、公式 `\beta`、图表 `table`、标签、断链、编译错误分组及过滤框。
  - ✅ 单击表格芯片后通过 Ribbon「引用 → 编辑节点…」提交单元格修改，状态栏显示「已更新 1 个表格单元格（可撤销）」；切源码模式确认表格首行为 `物种 & XX \\`，`\begin{tabular}` / `\end{tabular}` 完整。
- 未真机覆盖：查找替换栏与文档比较对话框的鼠标操作受 GUI 代理定位限制未截图确认，已用 offscreen GUI 测试覆盖（信号、diff 列表、合并结果）；建议人工复核这两处鼠标手感。
- 素材完整性：`paper_demo.tex`、`chip_edit_demo.tex` 均 1509 字节 / SHA-256 `a2144027a2d375c0d5806ab3e7ddb003e6ff017ad0250864e252898aa065bf30`；`v55_demo.tex` 已还原为 475 字节 / SHA-256 `34890f2e20e5e6d52abb87f31338d397e6b264c17a404cfd4864c4f6d57b9d64`；隔离桌面已释放。
- 交付：`Thesium-5.5.0-portable.zip` 98,199,274 字节 / SHA-256 `9093efde6e111a9555b06ac1e1e2c9cc17b6556841cfcc2f6db16355f3813d81` / 58 条目，`VERSION.txt=Thesium 5.5.0`，含 pandoc 与许可。公网与云端 releases 按既有约定未更新。真实分页/WYSIWYG、完整 track-changes、表格 AST 化见 `docs/ROADMAP.md`。

## 15. 5.5.1 删除/引用生命周期与中文 500 字论文全流程模拟（2026-11-29 21:40–22:30）

- 需求：用户反馈 Word/可视化模式“无法删除文字以及引用文献”。按“自动化测试跑全矩阵 + 真实桌面复验关键路径 + 边测边修”的口径执行；中文约 500 字，覆盖完整写作生命周期。
- 基线冻结：5.5.0 `ctest` 27/27；素材/exe SHA-256 与修复前源码快照在 `qa-real/e2e/baseline/`。
- 失败先行：新建 `test_delete_lifecycle`（DEL-01..07、REP-01），旧代码 **8/8 实质用例失败**，日志 `qa-real/e2e/baseline/delete_lifecycle_before.txt`。
- 根因：
  - `VisualEditor::mapViewRangeToSource()` 把“最后一个被删字符的源码偏移”直接当右开边界，`srcRemoved` 少 1；删 1 字被吞、删 N 字残留末字。
  - 上界误用投影数组大小，跨芯片选区只检查两端，文末插入越过 `\end{document}`。
  - 清空 citation keys 生成 `\cite{}`；没有引用专用删除入口；单个查找替换走 `QTextCursor::insertText` 继承同一 off-by-one。
- 修复：
  - `DocumentModel::applyProjectionRangeEdit()` 统一处理投影区间、受保护节点相交和源码回写；源码删除长度使用 `lastSrc - firstSrc + 1`，右开区间仅用于保护判定，避免误删不可见环境外壳。
  - `VisualEditor` 先做折叠视图→投影坐标映射再调用统一入口；文末插入钳制到 `\end{document}` 之前。
  - `NodeEditor::removeNode()` + `NodeEditDialog`「删除引用」按钮整条移除 cite；空 keys 被拒绝；`HealthReport::emptyCitations` 识别历史空引用。
  - `MainWindow` 单个替换与全部替换状态文案统一为“可撤销”。
- 回归：修复后 `ctest` **28/28 通过**，日志 `qa-real/e2e/ctest_after_fix.txt`；`DEL-01..07`、`REP-01` 全部由失败转为通过，原 27 项无回归。
- 全流程模拟：`tools/paper_write_e2e` 产出 `qa-real/e2e/run_20261129_221534/`（27 张步骤截图、`capture.log`、`result.json`、`final.tex`、`final.pdf`、`compile.log`）。结果 **25 PASS / 0 FAIL / 2 SKIP**；中文正文 546 字；Tectonic 编译退出码 0；2 项为 PDF 鼠标交互与已知关闭提示，按口径跳过。
- 真机验证：启动、打开 `paper_real.tex`、可视化模式正文与引用芯片可见均通过（`qa-real/e2e/real/desktop_04_loaded.png`、`desktop_07_clean.png`）。删除/撤销/引用删除的键盘操作受桌面会话侧边面板抢焦点干扰，未能取得可信截图，按计划降级为环境限制，不宣称真机视觉通过；自动化证据覆盖相应逻辑。
- 问题集合、严重性与证据索引详见 `docs/PAPER_WRITE_E2E_REPORT.md`。发布签名与公网 releases 状态不变。

