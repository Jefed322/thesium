# Thesium 真实用户试用指南（v5.2）

> 面向首批试用者：无需编译，解压即用。请把试用中发现的问题按文末模板反馈。
>
> 品牌更名说明：产品展示名已由 PaperStudio 改为 **Thesium**（2026-11-28）；当前版本 5.2.0，历史包 `Thesium-5.1.0-portable.zip` 仍可下载，环境变量与配置目录保持 `PAPERSTUDIO_*` 兼容。

## 一、拿到什么

一个 ZIP：`Thesium-5.2.0-portable.zip`（约 53MB），内含：

- `Thesium.exe`：Qt 6 原生论文编辑器（无需预装 Qt）
- `tools/tectonic/msvc/tectonic.exe`：LaTeX 编译器（无需预装 TeX Live）
- `install.ps1` / `uninstall.ps1`：可选的安装/卸载脚本
- `paperstudio_verify.exe`：真实联调自检工具（local / webdav / s3 / update）
- `docs/`：许可证、打包说明、验收清单、各版本报告

## 二、最低环境

- Windows 10 64 位 / Windows 11；建议 8GB 内存
- 中文输入需要系统已装中文输入法（应用本身不依赖）
- 在线文献检索与同步需要可访问互联网（离线也可用核心编辑/编译功能）

## 三、5 分钟上手

1. 解压 ZIP 到**不含中文与空格**的路径（例如 `D:\Thesium`）。
2. 双击 `Thesium.exe`。首次启动会创建配置目录 `%APPDATA%\Thesium`（配置、文献库、任务库、快照都在这里，备份只需拷这一个文件夹）。
3. 新建文档：菜单「文件 → 新建」或 `Ctrl+N`，输入一段中文并保存为 `.tex`。
4. 插入引用：右侧文献面板 → 添加本地 `.bib` 或在线检索 → 点「插入引用」。
5. 编译：`Ctrl+Return`（不是 `Ctrl+B`，`Ctrl+B` 在排版模式里是加粗）或菜单「编译 → 编译 PDF」，PDF 在右侧面板预览。
6. PDF 预览：工具栏可翻页（首页/上页/页码/下页/末页）、缩放（+/−）、切换「整页/适宽」；鼠标滚轮缩放、左键拖动平移；点击 PDF 任意位置反向定位源码。
7. 正向/反向定位：在 PDF 上 Ctrl+点击跳源码；源码光标处正向定位到 PDF。
8. 双模式：菜单「视图」切换**代码模式 / 排版模式**。排版模式为类 Word 编辑：标题/正文/强调可直接打字，改动实时写回 `.tex`；公式、引用、源码片段为受保护块，双击弹出专用编辑器。导言区（宏包/标题/作者）不在排版视图显示，请在代码模式编辑。
9. 布局被拖乱了：菜单「视图 → 重置布局」（`Ctrl+Shift+0`）恢复默认比例；「专注写作」（`Ctrl+Shift+F11`）隐藏侧栏与日志。
10. 检查更新：帮助 → 检查更新（公网清单已就绪，会下载并校验 SHA-256）。
11. 多端协作（需自建服务端）：设置里填入协作服务器地址与 token，多人打开同一文档即可实时同步。

## 四、试用重点（挑 2～3 项深入即可）

我们最想知道这些功能在真实机器上是否可靠：

1. **双模式无损往返**：源码 ↔ 可视化来回切换，中文/公式/环境是否丢失内容。
2. **引用链路**：插入引用、断链修复、在线检索（Crossref / arXiv / OpenAlex）。
3. **同步**：配一个真实 WebDAV（Nextcloud）或 S3（MinIO），跑一遍 `paperstudio_verify.exe`。
4. **版本树**：保存多个版本、创建分支、合并冲突。
5. **更新**：帮助 → 检查更新（需要交付方提供真实 manifest URL）。

联调工具示例（WebDAV 密码用环境变量，避免写进命令行历史）：

```powershell
$env:PAPERSTUDIO_WEBDAV_PASSWORD = '<你的密码>'
.\paperstudio_verify.exe --backend webdav --url 'https://dav.example.com/remote.php/dav/files/you/PaperStudio' --user '<用户名>' --json
```

退出码 0 且 JSON 里 `failed: 0` 表示后端可用。

## 五、数据与隐私

- 项目文件（`.tex`/`.bib`）始终是你自己的真实文件，应用不锁定、不上传。
- 文献库默认按项目隔离在 `<项目>/.paperstudio/library.bib`。
- 密码/Token 可用环境变量提供，不会写入配置文件：
  `PAPERSTUDIO_WEBDAV_PASSWORD`、`PAPERSTUDIO_S3_SECRET_KEY`、`PAPERSTUDIO_COLLAB_TOKEN`。
- 自动保存的崩溃快照在配置目录，仅用于恢复，不覆盖真实 `.tex`。

## 六、反馈模板

请复制以下内容填写并回传（可附截图/日志）：

```markdown
### 试用反馈
- 日期 / 反馈人：
- OS 版本 / 内存 / 分辨率：
- 安装包版本（VERSION.txt）：
- 试用功能（勾选）：双模式 / 引用 / 编译SyncTeX / WebDAV / S3 / 版本合并 / 协作 / 更新
- 联调工具结果（若跑了）：failed=__ skipped=__，后端类型=__

#### 问题 1
- 复现步骤：
- 预期结果：
- 实际结果：
- 是否稳定复现：是 / 否（频率：）
- 截图或日志路径：
- 严重级别：阻断 / 严重 / 一般 / 建议

#### 建议
- 你最希望下一步改进什么：
```

反馈回收后我们会按 `QA_ACCEPTANCE_CHECKLIST.md` 的放行标准判断 v5.0 是否可从试用版转为正式版。
