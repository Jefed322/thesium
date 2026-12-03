# PaperStudio v4.0 交付报告

日期：2026-11-28　版本：4.0.0

本阶段把 v3.0 的“接口与占位实现”升级为可运行的真实后端：WebDAV / S3 同步、RGA 字符级 CRDT 协同、版本树与三方合并、正式签名流程与自动更新。所有编辑最终仍回写 LaTeX 源码，保持“源码唯一真相”。

## 1. 真实 WebDAV / S3 同步后端

- `src/sync/HttpSyncSupport.{h,cpp}`：共用同步 HTTP 发送器（含自定义动词、超时、TLS 开关）、路径规范化与百分号编码、ETag→稳定修订号、HTTP 时间解析、Basic 认证。
- `src/sync/WebDAVSyncProvider.{h,cpp}`：
  - `PROPFIND Depth:0/infinity` 读取元数据，`GET`/`PUT`/`DELETE` 读写文件；
  - ETag 映射为 `RemoteFile.revision`，`put(expectedRevision)` 用 `If-Match` 实现乐观锁；
  - 支持 Basic / Bearer 认证，路径越界（`..`）防护；
  - `list()` 逐个 GET 填充内容，保证与 `SyncProvider` 契约一致。
- `src/sync/S3SyncProvider.{h,cpp}`：
  - 纯 Qt 实现 AWS Signature V4（HMAC-SHA256、CanonicalRequest、scope、签名头），无额外 SDK；
  - `ListObjectsV2` 分页、`GetObject`/`PutObject`/`HeadObject`/`DeleteObject`；
  - 支持 path-style（MinIO/自定义端点）与 virtual-hosted 风格、STS Session Token、`If-Match` 条件写；
  - ETag/Last-Modified 映射为统一修订号与时间。
- 设置页新增三种后端切换；密钥可用环境变量 `PAPERSTUDIO_WEBDAV_PASSWORD`、`PAPERSTUDIO_S3_SECRET_KEY` 覆盖。`MainWindow::onSyncNow()` 先读远端修订号再走 `SyncManager`，冲突进入离线队列并标记状态。

## 2. OT/CRDT 协同编辑

- `src/core/CrdtDocument.{h,cpp}`：RGA 字符级序列 CRDT。
  - 每个字符节点含唯一 `(site,counter)` 与 parent；同 parent 兄弟按 counter/site 确定性排序，保证并发收敛；
  - 删除是 tombstone，不破坏子树；
  - 支持乱序投递：父缺失的 Insert 与目标缺失的 Delete 进入 pending 队列，反复重试至无进展；
  - `diffToOperations(newText)` 用前后公共前缀/后缀压缩，把一次编辑器改动变成最小 replace 操作。
- `src/sync/HttpCollaborationProvider.{h,cpp}`：HTTP 协作后端，端点包含 `/api/presence`、`/api/ops`、`/api/snapshot`，支持 Bearer token、操作序列拉取、快照上传/下载。
- `MainWindow`：
  - 设置页启用协作后创建 provider 与 CRDT 实例，定时器轮询远端 ops 与 presence；
  - 本地改动经 `markDirty()` 生成 CRDT 操作并提交；
  - 远端操作经 `applyRemote()` 合并后回写源码视图/可视化视图，并重新检查引用健康；全程避免回环广播。

## 3. 版本树与三方差异合并

- `VersionRecord` 新增 `parents`、`branch`、`isMerge`、`isAnchor`。`VersionStore` 新增 `branches()`、`heads()`、`children()`、`createMerge()`，裁剪时保留仍被其他版本引用的父版本作为锚点。
- `src/core/TextMerge.{h,cpp}`：基于行 LCS 的 diff3 三方合并。稳定区直接输出；单侧修改自动采用；双方同区冲突则输出 `<<<<<<< LOCAL` / `=======` / `>>>>>>> REMOTE` 并记录冲突块，超过 2000 行降级为整体冲突。
- `VersionHistoryDialog`：显示分支/父版本摘要，支持“从此版本创建分支…”与“合并到当前…”。合并结果通过 `hasMergeResult()` / `mergedResult()` / `mergeConflictCount()` 返回主窗口，套用到源码并保留可撤销链路。
- 合并提交用 `createMerge()` 记录两个父节点，形成真正的版本树而非线性快照。

## 4. 正式签名与自动更新

- `packaging/windows/sign.ps1`：
  - 证书优先级：证书指纹（CurrentUser/LocalMachine 存储） > PFX > 自签测试证书；
  - 有 signtool 时 SHA-256 + RFC3161 时间戳，`-DualSign` 追加 SHA-1 兼容签名；
  - 无 SDK 时回退 `Set-AuthenticodeSignature`（本机实测可对 EXE 真实签名并生成清单）；
  - `-VerifyOnly` 仅验证；`-OutputManifest` 输出每个 exe/dll 的路径、SHA-256、大小、签名状态与证书信息。
  - **本轮实测**：`-GenerateTestCert` 成功签名 `PaperStudio.exe`，自签证书不受 Windows 信任属预期；生产仍需 OV/EV 证书 + Windows SDK。
- `packaging/windows/generate_update_manifest.ps1`：由发布 ZIP 生成 `version/channel/releaseDate/downloadUrl/sha256/size/notes` JSON。
- `src/update/UpdateChecker.{h,cpp}`：解析清单、语义版本比较、下载包并做 SHA-256 与大小校验，校验通过后才交给系统打开安装器/目录。
- 主窗口「帮助 → 检查更新…」手动触发；配置开启时启动 5 秒后按间隔自动检查（QSettings 记录上次检查时间）。下载校验失败会删除临时文件并提示。

## 验证结果

- 全量构建通过：Qt 6.8.3 + MinGW 13.1 + Ninja，CMake 4.4.5。
- `ctest` **16/16 通过**：
  - 新增 `v4_sync`（8 项）：WebDAV CRUD/乐观锁/Bearer、S3 CRUD/列表/签名头、ETag 稳定性；
  - 新增 `v4_collab`（含并发乱序收敛、pending、JSON round-trip、HTTP mock 往返）；
  - 新增 `v4_version`（三方合并、分支、合并提交、锚点裁剪）；
  - 新增 `v4_update`（清单解析、版本比较、下载/SHA-256 校验）。
- 全部 PowerShell 脚本通过语法解析；`sign.ps1 -GenerateTestCert` 实测通过并产出签名清单。
- 截图服务（BitBlt）仍不可用；GUI 交互由 Widget 自动化测试与单元测试覆盖，未做截图级人工核验。

## 交付文件

- `V4_REPORT.md`（本报告）
- `packaging/windows/PaperStudio-4.0.0-portable.zip`
- `packaging/windows/update-manifest.json`
- 更新后的 `README.md`、`packaging/windows/README.md`
- 新增/修改源码：`src/core/CrdtDocument.*`、`src/core/TextMerge.*`、`src/sync/HttpSyncSupport.*`、`WebDAVSyncProvider.*`、`S3SyncProvider.*`、`HttpCollaborationProvider.*`、`src/update/UpdateChecker.*`、`src/app/VersionStore.*`、`src/ui/VersionHistoryDialog.*`、`src/ui/SettingsDialog.*`、`src/app/MainWindow.*`
- 新增测试：`tests/unit/test_v4_sync.cpp`、`test_v4_collab.cpp`、`test_v4_version.cpp`、`test_v4_update.cpp`

## 已知边界 / 下一步

- 生产代码签名仍需在有 Windows SDK 与 OV/EV 证书的环境执行；本交付包含可复现流程与自签实测，不含受信任签名产物。
- 协作服务为 HTTP 轮询契约；若要毫秒级光标同步，可替换为 WebSocket 推送，CRDT 层不变。
- WebDAV `list()` 逐文件 GET，超大远端目录建议后续加并发/懒加载；S3 已支持分页。
- 自动更新的 `downloadUrl` 需要发布时指向真实托管地址；本包中的 manifest 使用占位 URL。
