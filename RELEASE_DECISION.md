# PaperStudio v5.0 发布决策（Go / No-Go）

> 决策日期：2026-11-28
> 依据：`QA_RESULTS.md` 全部真机验收结果 + `QA_ACCEPTANCE_CHECKLIST.md` 放行标准
> 状态：**已闭合（最终判定）**；后续任一阻断项解除后需重新判定

## 一、最终判定

| 发布形态 | 判定 | 说明 |
|---|---|---|
| **正式版（生产发布）** | **No-Go** | 放行标准第 1、2、5 条未满足；不具备有效可信签名、真实后端账号验收、GUI 人工验收 |
| **试用版（当前公网包）** | **Go** | 功能与技术链路全部通过；公网更新托管可用；明确标注 unsigned / 试用性质后可分发 |

当前公网包：`https://paperstudio-update.app.workbuddy.host/?sharecode=JAAA4BLPGV`
（未签名试用版；更新链路已真实下载 + SHA-256 校验通过）

## 二、放行标准逐条状态

| # | 放行标准 | 状态 | 证据 / 缺口 |
|---|---|---|---|
| 1 | 第 1～5、8、9 节无阻断或严重缺陷 | ⚠️ 部分 | 编译、SyncTeX、版本/合并、更新工具自检全绿；签名（1.7）自签不受信任；GUI 人工清单未执行 |
| 2 | 至少一个真实后端（WebDAV 或 S3）全绿 | ❌ 未满足 | 本地后端 9/9、缺凭据错误路径正确；真实账号未提供，`paperstudio_verify --backend webdav/s3` 未运行 |
| 3 | 协作服务端全绿或标注未验收 | ✅ 满足 | 真实服务端 + 双 WS 客户端 12/12 PASS，token 鉴权/房间隔离/增量/持久化均通过；公网部署待授权 |
| 4 | `ctest --test-dir build --output-on-failure` 全绿 | ✅ 满足 | 真机复跑 **17/17**；服务端单测 **8/8** |
| 5 | 有效代码签名与时间戳 | ❌ 未满足 | 签名脚本流程端到端验证通过（29 文件 + DigiCert RFC3161 时间戳），但使用本机自签证书，`Get-AuthenticodeSignature` 为 `UnknownError` / 不受信任 |

## 三、已闭合的链路

- 发布包完整性：ZIP SHA-256/大小与清单一致，真机启动正常。
- 编译：Tectonic 0.17.0 中文 ctexart + 引用 + SyncTeX 真机通过。
- 协作：token 鉴权、CRDT ops 广播、presence、房间隔离、断线增量、重启持久化。
- 在线文献：Crossref / arXiv / OpenAlex / PubMed 真实网络可达，Qt `testOnlineLive` PASS。
- 更新：公网托管已发布，真实下载 54 MB 包并通过 SHA-256 校验；错误哈希正确拒绝。
- CI：四个 workflow YAML 解析通过；Windows CI/Release 的 `qtwebsockets` 缺失与版本陈旧已修复。
- 签名流程：自签证书 + RFC3161 时间戳 + 签名清单生成链路已实测可用；生产证书到位后可一键重签。

## 四、剩余缺口与转 Go 条件

| 缺口 | 解除动作 | 所需输入 |
|---|---|---|
| 生产代码签名 | 用 OV/EV 证书重签并 VerifyOnly（Status=Valid） | PFX 路径 + 密码，或 GitHub `SIGN_CERT_*` Secrets |
| 真实同步后端 | 跑 `qa-real/verify_sync_backend.py webdav\|s3`，JSON `failed==0` | WebDAV URL/用户/密码 或 S3 endpoint/bucket/keys |
| 公网协作 | 部署服务端 + TLS 反代，2～3 台机器并发验收 | 服务器/域名/正式 token，或授权部署到公网 |
| 跨平台实机 | macOS / Ubuntu 构建 + ctest + 打包 | 对应机器（WSL 在本机被安全策略禁止，Docker 不可用） |
| GUI 人工验收 | 2 名试用者按 `QA_ACCEPTANCE_CHECKLIST.md` 逐项点击 | 试用者与回收的 `QA_RESULTS.md` |

任一缺口解除后更新 `QA_RESULTS.md` 对应条目，并重新执行本决策判定。

## 五、决策签署

- 判定人：WorkBuddy 真机自动化验收（基于可复现证据，不替代人工签字）
- 判定：正式版 **No-Go** / 试用版 **Go**
- 复核触发：上述任一缺口解除，或产品/平台/依赖发生变更

## 六、5.5.1 删除缺陷修复说明（2026-11-29）

- 5.5.1 修复了可视化删除/引用删除的阻断与严重缺陷：ctest 28/28，全流程模拟 25 PASS / 0 FAIL / 2 SKIP，详见 `docs/PAPER_WRITE_E2E_REPORT.md`。
- 该修复不改变本文件的发布判定：正式版仍 **No-Go**（签名、真实后端、GUI 人工清单缺口未解除），试用版仍 **Go**。公网与云端 releases 按既有约定不更新。
