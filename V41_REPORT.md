# PaperStudio v4.1 发布就绪 · 交付报告

日期：2026-11-28
版本：4.1.0
主题：把 v4.0 的功能面收敛为**可发布、可验收、可复现流水线**的状态。

## 一、本阶段目标与取舍

v4.0 已经铺开真实 WebDAV/S3、RGA 协作、版本树与合并、签名与更新四组能力，
但仍是"功能完成、发布未就绪"。v4.1 **不堆新功能**，只补发布闭环的三块短板：

1. 真实后端只在 mock 下验证过 → 提供联调自检工具，让真实环境验证可一键执行；
2. GUI 交互无法截图人工核验 → 提供结构化 QA 人工验收清单与放行标准；
3. 构建/打包/签名全靠手动 → 提供 GitHub Actions CI 与标签发布流水线。

"真实用户试用"与"v5.0 协作服务端/跨平台"作为后续阶段，本阶段只准备分发与反馈材料。

## 二、交付内容

| 类别 | 文件 | 说明 |
|---|---|---|
| 联调工具 | `tools/verify/main.cpp` | 复用 `paper_sync`/`paper_update`，不重复实现协议 |
| 联调工具 | `paperstudio_verify.exe`（随包） | local/webdav/s3/update 四种模式，文本或 JSON 报告 |
| QA | `QA_ACCEPTANCE_CHECKLIST.md` | 11 节人工验收项 + Go/No-Go 放行标准 + 缺陷模板 |
| CI | `.github/workflows/ci.yml` | push/PR：配置→构建→ctest→打包→更新清单→上传工件 |
| CI | `.github/workflows/release.yml` | 标签触发：签名+校验+GitHub Release；无证书则标 unsigned |
| 试用 | `TRIAL_GUIDE.md` | 5 分钟上手、试用重点、隐私、反馈模板 |
| 试用 | `TRIAL_FEEDBACK_TEMPLATE.md` | 可直接复制的空白反馈模板 |
| 打包 | `packaging/windows/build_package.ps1` | 纳入 `paperstudio_verify.exe` 与新文档 |
| 版本 | CMake / main.cpp / MainWindow | 统一升到 4.1.0 |

## 三、联调工具设计要点

- **单一真相**：ping / put / has / fetch / list / 乐观锁 / remove / 清理，全部走产品代码路径，
  避免"工具通过但应用不通过"的假阳性。
- **自适应跳过**：服务端不返回可解析 revision 时，乐观锁检查记为 `SKIP` 而非强行失败；
  用 `--no-probe-write` 可切到只读检查。
- **凭据安全**：密码与密钥优先读环境变量
  `PAPERSTUDIO_WEBDAV_PASSWORD`、`PAPERSTUDIO_S3_SECRET_KEY`、`PAPERSTUDIO_COLLAB_TOKEN`，
  不写入命令行历史。
- **CI 友好**：`--json` 输出结构化结果，`failed`/`passed`/`skipped` 字段明确；退出码 0 全绿、1 有失败、2 参数错误。

本地后端自检结果（9/9 通过，退出码 0；`--no-probe-write` 只读模式 2 通过 / 1 跳过 / 0 写入）：

```
ping / put(新建) / has / fetch(内容一致) / list(枚举包含)
put(正确 revision 乐观写) / put(错误 revision 应冲突) / remove / has(删除后不存在)
```

## 四、CI/CD 流水线

### ci.yml
- 触发：push / PR 到 main/master，或手动。
- 环境：windows-2022 + Qt 6.8.3 (MSVC) + MSVC + Ninja。
- 步骤：checkout → 安装 Qt → 配置 → 构建 → **ctest 全量** → 打包+更新清单 → 联调工具自检 → 上传工件。
- 更新清单的 `downloadUrl` 由 `${{ github.repository }}` 自动拼出，指向对应版本的 release 资产。

### release.yml
- 触发：`v*` 标签或手动输入版本。
- 签名：优先仓库 Secrets 中的证书指纹，其次 base64 PFX（`-DualSign`）；
  签名后执行 `sign.ps1 -VerifyOnly` 验证。
- **无证书降级**：打印 `unsigned` 并继续产出未签名包，Release 说明中标注 `Signed: false`，
  不伪装成已签名产物。
- 资产：ZIP + update-manifest.json + signed-files.json（若签名）。

### 需要的仓库 Secrets
`SIGN_CERT_BASE64`、`SIGN_CERT_PASSWORD`、`SIGN_THUMBPRINT`（可选）。
未配置签名 Secrets 时，发布流程仍可用，只是产物为 unsigned。

## 五、验证结果

| 项 | 结果 |
|---|---|
| 全量 CMake/Ninja 构建 | 通过（含新目标 `paperstudio_verify`） |
| `ctest --test-dir build --output-on-failure` | 16/16 通过（见下方交付时复核） |
| `paperstudio_verify.exe --backend local --json` | 9 passed / 0 failed / 0 skipped，退出码 0 |
| 两个 GitHub Actions workflow | YAML 解析通过（PyYAML safe_load） |
| PowerShell 脚本 | 语法校验通过（Parser::ParseFile） |

## 六、仍需外部条件（诚实标注）

1. **真实后端联调**：本机没有 Nextcloud / MinIO / 生产 WebDAV 账号。
   工具已就绪，但未在真实服务端跑过；这一步必须由持有账号的一方执行。
2. **正式签名**：本机无 OV/EV 证书、无 Windows SDK / signtool。
   CI 已支持从 Secrets 注入证书，但仓库未配置 Secrets，因此本次交付的包为 **unsigned**。
3. **更新托管**：`update-manifest.json` 的 `downloadUrl` 仍是 `example.com` 占位。
   正式发布需替换为 GitHub Releases / OSS 的真实 HTTPS 地址。
   本次包 SHA-256：`7451a75ffbf64283baf7fab8df0cf6df7107579af56ef6fef159305d2434e786`（与清单一致）。
4. **协作服务端**：v4.0 实现了客户端 CRDT 与 HTTP 契约，但没有自带服务端。
   QA 清单第 7 节需在提供服务端后验收。
5. **截图级人工核验**：截图服务不可用，GUI 交互靠 Widget 自动化测试与人工清单覆盖。

## 七、建议的下一步顺序

1. 配置真实 WebDAV / MinIO 测试账号 → 跑 `paperstudio_verify.exe` → 填 `QA_RESULTS.md`。
2. 招募 2～5 名试用者按 `TRIAL_GUIDE.md` 试用并回收反馈。
3. 在 GitHub 仓库配置签名 Secrets 与 Releases → 用 `release.yml` 发一个正式签名版。
4. 上述闭环通过后再进入 **v5.0：协作服务端（WebSocket + 房间/权限/持久化）+ macOS/Linux 跨平台**。
