# PaperStudio v5.0 协作服务端与跨平台 · 交付报告

日期：2026-11-28
版本：5.0.0
主题：从"客户端有协作能力但没有服务端"补齐为**自带协作服务端 + 实时 WebSocket + 三平台构建**。

## 一、本阶段目标

v4.0/v4.1 的协作只有客户端 CRDT 与 HTTP 契约，缺真实服务端；构建只覆盖 Windows。
v5.0 补两块：

1. **协作服务端**：房间隔离、token 权限、SQLite 持久化、WebSocket 实时广播；
2. **跨平台**：macOS / Linux 的构建、测试与打包路径，平台差异集中处理。

## 二、交付内容

| 类别 | 文件 | 说明 |
|---|---|---|
| 服务端 | `server/app.py` | aiohttp 应用，HTTP API + WS 端点 + 命令行参数 |
| 服务端 | `server/auth.py` | token 解析、readonly/readwrite 权限、房间授权 |
| 服务端 | `server/store.py` | sqlite3 持久化（rooms/ops/snapshots/presence） |
| 服务端 | `server/README.md` | API 契约、WS 消息格式、权限配置、部署与安全提示 |
| 服务端 | `server/Dockerfile`、`docker-compose.yml`、`requirements.txt` | 一键部署 |
| 服务端测试 | `tests/server/test_server.py` | 8 个用例（unittest + aiohttp test utils） |
| 客户端 | `src/sync/WebSocketCollaborationProvider.h/.cpp` | QtWebSockets 实时通道，自动重连 + 增量补发 |
| 客户端测试 | `tests/unit/test_v5_websocket.cpp` | mock WS 服务端，覆盖握手/hello/ops/presence/重连 |
| 集成 | `src/app/MainWindow.*` | 实时模式接线：ops/snapshot/presence 信号→CRDT→源码 |
| 配置 | `src/ui/AppSettings.*`、`SettingsDialog.*` | 新增「WebSocket 实时协作」开关，默认开 |
| 跨平台 | `MainWindow::resolveTectonicPath()` | 平台差异路径 + PATH 兜底 |
| 跨平台 | `UpdateChecker::install()` | .dmg / .AppImage / 压缩包支持 |
| 跨平台 | `.github/workflows/macos.yml`、`linux.yml` | 构建 + ctest + 打包 + 上传 |
| 跨平台 | `packaging/macos/build_package.sh`、`packaging/linux/build_package.sh` | .app ZIP / tar.gz |
| 文档 | `CROSS_PLATFORM.md` | 支持矩阵、平台差异、本地构建命令、已知限制 |
| 版本 | CMake / main.cpp / MainWindow | 统一升到 5.0.0 |

## 三、协作服务端设计要点

- **HTTP 兼容**：完全保留 v4.0 的 `health / presence / ops / snapshot` 端点与字段，旧客户端无需改动即可连新服务端。
- **WS 实时**：连接后服务端立即发 `hello`（最新 seq + presence + snapshot）；
  客户端提交 ops 后服务端分配 seq、持久化并广播给同房间其他连接；presence 同样广播；断线清理在线状态。
- **房间隔离**：房间即 `docId`，跨房间的 ops/presence/snapshot 完全隔离；每个 doc 独立递增 seq。
- **权限**：`PAPERSTUDIO_COLLAB_TOKENS` 格式 `token:readwrite:roomA,roomB;token2:readonly:*`；
  未配置为开发模式（允许匿名读写，日志告警）；readonly 不能写 ops/snapshot。
- **持久化**：SQLite 存 ops/snapshot/presence，服务重启后 seq 不回退、内容可恢复。
- **部署**：`python -m server.app` 或 `docker compose up -d`。生产必须配 token + TLS 反向代理。

## 四、客户端实时协作接线

- `WebSocketCollaborationProvider` 基于 QtWebSockets：URL 自动拼 `/ws?doc=&userId=&token=`，
  JSON 文本帧收发，指数退避重连（500ms→30s），重连按最后 seq 请求增量。
- 主窗口三种信号：
  - `opsReceived` → `CrdtDocument::applyRemote` → 回写源码（源码唯一真相不变）；
  - `snapshotReceived` → 以快照为基线重置 CRDT 并合入；
  - `presenceReceived` → 状态栏显示在线协作者。
- 本地编辑经 `diffToOperations` 生成 ops 后走 WS 实时推送；设置页可关闭实时模式退回 HTTP 轮询。
- 修复的集成 bug：`publishLocalCrdtChange()` 原守卫只检查 HTTP provider，实时模式下会提前返回；
  已改为检查两个通道之一存在即可。

## 五、验证结果

| 项 | 结果 |
|---|---|
| 全量 CMake/Ninja 构建（含 QtWebSockets 模块） | 通过 |
| C++ `ctest --test-dir build --output-on-failure` | **17/17 通过**（新增 `v5_websocket`） |
| Python `python -m unittest discover -s tests/server -v` | **8/8 通过** |
| 真实服务端启动 + health/POST ops | 通过（seq 正确递增） |
| 真实双客户端 WS 交叉验证 | 通过：两端 hello；alice 提交 ops，bob 收到广播（seq=1, from=alice）；presence 广播 1 人 |
| 两个新 GitHub Actions workflow | YAML 解析预期由 CI 执行（本机未跑 macOS/Linux） |
| 版本一致性 | CMake / main.cpp / 窗口标题均 5.0.0 |
| Windows 便携包 | `PaperStudio-5.0.0-portable.zip`（54MB/51 条目，含 Qt6WebSockets.dll、V50_REPORT、CROSS_PLATFORM）；清单 SHA-256 与包实测一致，最终值以 `update-manifest.json` 为准 |

## 六、仍需外部条件（诚实标注）

1. **macOS / Linux 未在实机验收**：本机只有 Windows + MinGW 工具链，两个平台的产物由 CI 生成，
   需要相应机器跑一遍 `CROSS_PLATFORM.md` 的验收命令；CI 可能因环境差异需要调整。
2. **macOS 签名/公证未配置**：`.app` 未签名未公证，首次打开需右键 → 打开。
3. **Linux 仅 tar.gz**：未做 AppImage/Flatpak；不同发行版 glibc 兼容性需注意。
4. **生产协作权限与 TLS**：本机验证用开发模式（匿名读写）；生产需配置 token 并用 Nginx/Caddy 做 TLS 反代。
5. **截图级人工核验**：截图服务仍不可用；GUI 交互由 Widget 自动化测试与 QA 清单覆盖。
6. **CI Secrets**：签名仍依赖仓库配置 `SIGN_CERT_*`；未配置则产出 unsigned 包。

## 七、建议下一步

1. 在 macOS / Linux 实机各跑一次构建 + ctest + 打包，修 CI 环境差异；
2. 用 `docker compose up -d` 起协作服务，配 token，让 2～3 台机器做真实并发编辑验收；
3. 完成 v4.1 的试用反馈闭环（真实 WebDAV/MinIO 联调 + 试用者回收）；
4. 如需要，下一阶段可做：协作服务端房间持久化 UI、在线成员光标渲染、大规模文档性能优化。
