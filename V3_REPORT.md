# PaperStudio v3.0 交付报告

日期：2026-11-28　版本：3.0.0

本阶段交付三项能力：版本历史与差异、安装包数字签名流程、云同步/协作接口落地。

## 1. 版本历史与差异

**分层设计**：与 v2.1 的崩溃恢复快照（`SessionStore`，单一、定时覆盖）分离，`VersionStore` 保存的是用户主动创建、不会被自动覆盖的不可变版本。

- `src/core/TextDiff.{h,cpp}`：逐行 LCS 差异算法，输出 `DiffLine`（Context/Added/Removed）与行号；超 2000 行自动降级为整体替换，避免 O(n·m) 内存爆炸；`toHtml()` 生成带底色的差异视图。
- `src/app/VersionStore.{h,cpp}`（归入 `paper_persist`）：每文档按路径哈希独立目录，`index.json` 存元信息、每版本一份 `.tex`，`QSaveFile` 原子写入；默认保留最近 50 个版本，自动裁剪。
- `src/ui/VersionHistoryDialog.{h,cpp}`：左侧版本列表（时间/说明/字数），右侧与当前文档的逐行差异（绿=新增/红=删除），支持恢复（走撤销栈）与删除。
- 主菜单「文件 → 保存版本…（Ctrl+Shift+S）」「文件 → 版本历史…」；恢复后引用健康重新检查并标记为未保存。

## 2. 安装包数字签名

本机无 signtool（未装 Windows Kits 10）、无代码签名证书，因此交付的是**完整可复现的签名流程**而非已签名产物。

- `packaging/windows/sign.ps1`：对 stage 目录所有 `.exe`/`.dll` 做 Authenticode 签名（SHA-256 + RFC3161 时间戳，默认 DigiCert），签后自动验证。支持两种模式：
  - 生产：传入 `-CertificatePath`(PFX) + `-CertificatePassword`，自动探测 Windows Kits 的 `signtool.exe`（或 `-SignToolPath` 显式指定）。
  - 自签测试：`-GenerateTestCert` 用 `New-SelfSignedCertificate` 生成测试证书，仅本机流程验证，Windows 不信任。
- `build_package.ps1` 增加可选签名参数，签名在压缩包生成前插入。
- `packaging/windows/README.md` 补充完整签名命令、前置条件与生产证书建议（OV/EV）。
- 修复 PowerShell 5.1 以 ANSI 读取 UTF-8 无 BOM 脚本时中文行注释吞并下一行代码的语法问题（改为英文注释 + 参数数组 splatting）。

**验证**：`sign.ps1` / `build_package.ps1` 语法校验通过；无证书跳过路径实测正常退出（EXIT=0）；`New-SelfSignedCertificate` 在本机可用。**限制**：缺 Windows SDK 与生产证书，未执行真实签名；具备条件的目标环境可直接运行。

## 3. 云同步 / 协作接口落地

采用接口优先、本地实现验证的策略，真实云后端（WebDAV/S3/自建服务）实现同一接口即可接入。

- `src/sync/SyncProvider.h`：`SyncProvider` 抽象接口（ping/list/fetch/has/put/remove），`put` 支持 `expectedRevision` 乐观锁（冲突检测）。
- `src/sync/LocalSyncProvider.{h,cpp}`：以本地目录作“远端”验证整条链路，含修订号、etag、越界路径防护（拒绝 `..`）、`.paper-sync-state.json` 元数据。
- `src/sync/SyncManager.{h,cpp}`：状态机（Idle/Syncing/UpToDate/Offline/Conflict/Error）+ 离线变更队列（断网 enqueue、恢复 flush）+ `syncDocument()` 冲突检测；状态变化发信号驱动 UI。
- `src/sync/Collaboration.h`：`CollaborationProvider` 协作接口（presence 发布/拉取、远端编辑提交/拉取）与单机空实现 `NullCollaborationProvider`，为未来 OT/CRDT 协同预留数据结构。
- 设置页新增「同步目录」（空=未启用）；主菜单「同步 → 立即同步（Ctrl+Shift+Y）」；工具栏同步状态标签（●已同步 / ⚠离线或冲突 / ○未配置）。
- `AppConfig` 新增 `syncRootDir`，QSettings 持久化。

## 验证结果

- 全量构建通过（Qt 6.8.3 + MinGW 13.1 + Ninja，CMake 3.25）。
- `ctest` **12/12 通过**（新增 `v3` 10 项：diff 增删/还原/HTML/大文档降级、版本创建-列出-读取-裁剪-删除、本地同步推拉、乐观锁冲突、离线队列、协作接口、同步配置持久化）。
- 版本号统一升至 3.0.0（`CMakeLists.txt` / `main.cpp` / 窗口标题）。
- 截图服务（BitBlt）在本会话持续不可用，GUI 交互由 Widget 自动化用例与单元测试覆盖，未做截图级人工核验。

## 交付文件

- `V3_REPORT.md`（本报告）
- `packaging/windows/PaperStudio-3.0.0-portable.zip`
- 更新后的 `README.md`、`packaging/windows/README.md`
- 新增源码：`src/core/TextDiff.*`、`src/app/VersionStore.*`、`src/ui/VersionHistoryDialog.*`、`src/sync/*`
- 新增测试：`tests/unit/test_v3.cpp`

## 已知边界 / 下一步

- 同步为本地占位后端，未接真实云服务；协作接口为空实现（仅数据契约）。
- 版本历史无分支/合并，仅线性快照。
- 数字签名需在有 Windows SDK + OV/EV 证书的环境执行。
- v4.0 可做：真实 WebDAV/S3 同步后端、OT/CRDT 协同编辑、版本树与差异合并、正式签名与自动更新。
