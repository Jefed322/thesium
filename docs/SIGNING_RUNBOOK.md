# Thesium 代码签名执行手册

**状态（2026-12-09）**：签名链路已实测可用，但**尚未取得受信任的代码签名证书**。当前 Releases 里的包为未签名包。

## 一、已验证的事实

- `packaging/windows/sign.ps1` 全流程实测通过：生成测试证书 → 签名 `Thesium.exe` → 校验签名 → 输出 `signed.json`。
  - 测试命令：`sign.ps1 -TargetDir <目录> -GenerateTestCert -OutputManifest signed.json`
  - 实测结果：`All 1 file(s) signed and verified successfully.`
  - 自签证书**不被 Windows 信任**，仅用于验证流程，不能用于发布。
- 当前证书指纹（自签测试，勿用于生产）：`FAE06DCBDE644B296866B1CB0423216BFD51CE93`
  - 由 `-GenerateTestCert` 生成，保管在 `%LOCALAPPDATA%\Temp\paperstudio-test-signing.pfx`。
- `.github/workflows/release-signpath.yml` 已具备签名发布流程，需要 4 个 Secrets。
- SignPath Foundation 申请答案已备妥：`docs/SIGNPATH_APPLICATION_FORM.txt`，已更新到 6.1.5 的实际状态。

## 二、两条获取证书的路径

### 路径 A：SignPath Foundation（开源项目免费，推荐先试）

1. 打开 https://signpath.org/apply ，把 `docs/SIGNPATH_APPLICATION_FORM.txt` 中的答案逐项粘贴。
2. 人工完成 reCAPTCHA、勾选行为准则与数据同意、点 Submit。**这三步无法由脚本代劳。**
3. 审批通过后按 `docs/SIGNPATH_APPLICATION.md` 的「After approval」执行：
   - 用 GitHub 登录 https://app.signpath.io 并启用 2FA；
   - 添加预定义 **GitHub.com** Trusted Build System，关联 Thesium 项目；
   - 安装 SignPath GitHub App 并授权该仓库；
   - 记录 Organization ID / project slug / signing policy slug；
   - 创建仅授权本项目与策略的 API token。
4. 在仓库 Settings → Secrets and variables → Actions 添加：

   | Secret | 值 |
   |---|---|
   | `SIGNPATH_API_TOKEN` | 上一步生成的 token |
   | `SIGNPATH_ORGANIZATION_ID` | 组织 ID |
   | `SIGNPATH_PROJECT_SLUG` | 项目 slug |
   | `SIGNPATH_SIGNING_POLICY_SLUG` | 签名策略 slug |

5. SignPath 的 Artifact Configuration 根节点设为 `<zip-file>`，输入为便携 ZIP，由 SignPath 对包内 `Thesium.exe` 签名并返回签名后的 ZIP。
6. 推送新的 `v*` tag 触发 `.github/workflows/release-signpath.yml`，确认签名校验步骤通过后再发布 Release。

### 路径 B：自购 OV/EV 代码签名证书

拿到 `.pfx` 后有两种用法：

```powershell
# 方式 1：直接用 PFX
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -TargetDir packaging\windows\stage\Thesium `
  -CertificatePath C:\path\to\cert.pfx -CertificatePassword <pwd> `
  -OutputManifest packaging\windows\signed-files.json

# 方式 2：先把证书导入 CurrentUser\My，再用指纹
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -TargetDir packaging\windows\stage\Thesium `
  -CertificateThumbprint <SHA1> `
  -OutputManifest packaging\windows\signed-files.json
```

配套 GitHub Secrets：`SIGN_CERT_PASSWORD`、`SIGN_THUMBPRINT`（或 PFX 的 base64）。`release.yml` 已按这两条路径写好条件分支。

## 三、发布前必须做的验证

```powershell
# 1. 签名后逐文件校验
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -TargetDir packaging\windows\stage\Thesium -VerifyOnly

# 2. 核对签名清单
Get-Content packaging\windows\signed-files.json | ConvertFrom-Json

# 3. 核对包哈希
Get-FileHash packaging\windows\Thesium-6.1.5-portable.zip -Algorithm SHA256
```

签名后的包应重新上传 Release，并在 Release 说明中标注签名者、时间戳与新的 SHA-256。

## 四、预期限制

SignPath Foundation 签发的是 OV 级证书：能消除「未知发布者」，但**不保证立即获得 SmartScreen / Smart App Control 信誉**。信誉需要稳定的发布者身份与持续的版本发布逐步累积。EV 证书才能更快通过 SmartScreen。
