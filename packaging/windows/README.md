# PaperStudio Windows 安装包

采用 Qt 官方 `windeployqt` 部署运行库，不依赖用户机器预装 Qt。分发物为 ZIP，内含安装/卸载脚本与 Tectonic 编译器。

## 制作安装包

在 PowerShell 中执行（路径按本机 Qt 安装位置调整）：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build_package.ps1 -QtBin "D:\Qt\6.8.3\mingw_64\bin" -Version 4.0.0
```

产出：`packaging/windows/PaperStudio-4.0.0-portable.zip`。

脚本会：
1. 复制 `build/PaperStudio.exe` 到暂存目录；
2. 用 `windeployqt` 复制 Qt6 核心库、平台插件、PDF/网络/SQL 插件；
3. 复制 `tools/tectonic/msvc/tectonic.exe` 与许可证/说明文档；
4. 打成 ZIP。

## 安装

解压 ZIP 后，在解压目录执行：

```powershell
powershell -ExecutionPolicy Bypass -File install.ps1
```

默认安装到 `%LOCALAPPDATA%\PaperStudio`，并创建桌面与开始菜单快捷方式。可指定其他目录：

```powershell
powershell -ExecutionPolicy Bypass -File install.ps1 -InstallDir "D:\Apps\PaperStudio"
```

## 卸载

```powershell
powershell -ExecutionPolicy Bypass -File uninstall.ps1
```

如安装到了自定义目录，需同时传入 `-InstallDir`。

## 数字签名（v4.0）

`sign.ps1` 对暂存目录内所有 `.exe` / `.dll` 做 Authenticode 签名并验证。证书选择优先级为：
`-CertificateThumbprint`（证书存储） > `-CertificatePath`（PFX） > `-GenerateTestCert`（自签测试）。

优先使用 `signtool.exe`（SHA-256 + RFC3161 时间戳）；未安装 Windows SDK 时，若已取得带私钥的证书对象，
则用 `Set-AuthenticodeSignature` 作为后备，因此本机自签测试也能真实写入签名。

**生产签名（需 OV/EV 代码签名证书）**：

```powershell
# 方式一：打包时直接签名（PFX + 密码）
powershell -ExecutionPolicy Bypass -File packaging\windows\build_package.ps1 `
  -QtBin "D:\Qt\6.8.3\mingw_64\bin" -Version 4.0.0 `
  -CertificatePath "D:\certs\paperstudio.pfx" -CertificatePassword "密码"

# 方式二：按证书指纹从 CurrentUser\My / LocalMachine\My 选取证书
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -CertificateThumbprint "A1B2C3D4E5F6..."

# 方式三：对已暂存目录单独签名（PFX）
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -CertificatePath "D:\certs\paperstudio.pfx" -CertificatePassword "密码"

# SHA1 + SHA256 双签名（兼容旧系统；追加签名需 signtool.exe）
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -CertificateThumbprint "A1B2C3D4E5F6..." -DualSign

# 仅验证现有签名，不修改文件（无需证书）
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 -VerifyOnly

# 输出已签名文件清单（path / sha256 / size / signed / status / signer / thumbprint / time）
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 `
  -CertificateThumbprint "A1B2C3D4E5F6..." -OutputManifest signed-files.json
```

签名使用 SHA-256 + RFC3161 时间戳（默认 DigiCert），证书过期后签名仍有效。EV 证书可立即获得 SmartScreen 信誉。
验证失败时：自签证书允许“签名存在但不受信任”（仅打印说明），生产证书则脚本抛错终止。

**自签测试**（无生产证书时验证流程）：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\sign.ps1 -GenerateTestCert
```

会生成 `CN=PaperStudio Test Signing` 自签证书（CurrentUser\My）并签名；**自签证书不被 Windows 信任**，仅用于本机流程自测，不得对外发布。

**本机现状**：当前机器没有生产代码签名证书，也未安装 Windows SDK。因此交付的是**可复现的签名流程与脚本**，而不是已签名的二进制。请在具备 OV/EV 证书与 SDK 的构建机上执行上述命令。三个脚本均已通过 `[System.Management.Automation.Language.Parser]::ParseFile` 语法校验。

## 自动生成更新清单（v4.0）

打包时可同时生成 `update-manifest.json`：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build_package.ps1 `
  -QtBin "D:\Qt\6.8.3\mingw_64\bin" -Version 4.0.0 `
  -DownloadUrl "https://downloads.example.com/PaperStudio-4.0.0-portable.zip" `
  -GenerateUpdateManifest `
  -UpdateManifestPath "packaging\windows\update-manifest.json" `
  -ReleaseNotes "v4.0 自动更新支持"

# 或基于已有 ZIP 单独生成
powershell -ExecutionPolicy Bypass -File packaging\windows\generate_update_manifest.ps1 `
  -ZipPath .\PaperStudio-4.0.0-portable.zip -Version 4.0.0 `
  -DownloadUrl "https://downloads.example.com/PaperStudio-4.0.0-portable.zip" `
  -ReleaseNotes "v4.0 自动更新支持"
```

`build_package.ps1` 还可将签名参数透传给 `sign.ps1`：`-CertificateThumbprint`、`-DualSign`、
`-VerifyOnly`、`-HashAlgorithm`、`-SignOutputManifest`（签名清单输出路径）。

### manifest 字段

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `version` | string | 必填，语义化版本，如 `4.0.0`；`UpdateChecker::isNewer` 据此比较 |
| `channel` | string | 更新通道，默认 `stable` |
| `releaseDate` | string | ISO 8601 UTC 发布时间 |
| `downloadUrl` | string | ZIP 的公开 HTTPS 下载地址 |
| `sha256` | string | ZIP 的 SHA-256（小写 hex），客户端下载后强制校验 |
| `size` | number | ZIP 字节数，用于下载前的完整性预检查 |
| `notes` | string | 更新说明，可含多行文本 |

示例：

```json
{
  "version": "4.0.0",
  "channel": "stable",
  "releaseDate": "2026-11-28T10:00:00Z",
  "downloadUrl": "https://downloads.example.com/PaperStudio-4.0.0-portable.zip",
  "sha256": "0f1e...",
  "size": 123456789,
  "notes": "v4.0 自动更新支持"
}
```

### 托管要求

- 清单与 ZIP 必须托管在**同一个可信 HTTPS 域名**下；客户端只会校验下载文件的 SHA-256，不会自动信任 HTTP 来源。
- 清单 URL 需稳定（例如 `https://downloads.example.com/paperstudio/stable.json`），客户端定期 GET 检查；返回非 2xx 或 JSON 无效时视为“暂无更新”。
- 发布新版本时**先上传 ZIP，再发布清单**，避免客户端拿到清单却下载不到文件。
- `sha256` 必须与上传的 ZIP 完全一致，否则客户端下载后会删除文件并报校验失败。
- 客户端下载缓存位于 `%TEMP%\paperstudio-updates`，`install()` 仅调用系统 Shell 打开 `.exe`/`.msi` 或定位 `.zip` 所在目录，**不做静默安装**。

### C++ 集成 API

`src/update/UpdateChecker.h` 提供 `paper::update` 命名空间：

- `UpdateInfo::fromJson()` / `isValid()`：解析并校验清单。
- `UpdateChecker::check(url, &error)`：同步 GET 清单。
- `UpdateChecker::isNewer(candidate, current)`：语义化版本比较。
- `UpdateChecker::download(url, sha256, name, size)`：下载并校验，返回 `DownloadResult`。
- `UpdateChecker::verifyFileSha256(path)`：分块计算文件 SHA-256。
- `UpdateChecker::install(path, &error)`：打开更新包或所在目录。

CMake 侧需构建 `paper_update`（`src/update/UpdateChecker.cpp`），单元测试 `test_v4_update` 依赖
`Qt6::Test`、`Qt6::Network`、`Qt6::Core` 与 `paper_update`。

## 说明

- 文献库与设置保存在 `%LOCALAPPDATA%\PaperStudio\PaperStudio`（QSettings / AppLocalDataLocation）。
- 程序优先使用 `tools/tectonic/msvc/tectonic.exe`；也可在「编辑 → 设置」中指定其他 Tectonic 路径。
- 安装包中的 `install.ps1` / `uninstall.ps1` 为 ASCII 编码，避免 PowerShell 5.1 中文路径乱码。
