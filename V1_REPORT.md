# PaperStudio v1.0 交付报告

日期：2026-11-28
版本：1.0.0
对应设计方案：§4 核心功能、§5 界面与交互、§6 阶段 v1.0
结论：**v1.0 四项交付全部完成**——citation 悬停卡片、断链一键修复、设置页、Windows 正式安装包。

---

## 1. 交付内容

### 1.1 citation 悬停卡片
- `src/editor/SourceEditor.{h,cpp}`：启用鼠标跟踪，鼠标移动时把源码 offset 与全局坐标发给主窗口。
- `src/ui/CitationCard.{h,cpp}`：纯函数 `citationCardHtml(keys, library)` 生成富文本卡片，显示题名、作者、年份、期刊/会议、key、DOI。
- `src/app/MainWindow.cpp`：判断光标是否落在 `\cite{...}` 片段内，命中则用 `QToolTip` 显示卡片；断链 key 以红色标出「未在本地库找到」。

### 1.2 断链一键修复
- `src/ui/CitationFixDialog.{h,cpp}`：
  - 左侧列出断链 key 与所在行；
  - 右侧为本地库候选（可按题名/作者/key 过滤）；
  - 支持「替换为选中条目」「移除该 key」「自动匹配相似 key」（按 key 共同前缀/包含关系打分，阈值 0.6）；
  - 底部实时预览 `old → new / 移除`，未处理的项不允许确认。
- `paper::applyCitationFixes()`：只改 `\cite` 片段内的 key，从后往前替换，避免 offset 漂移；置空的命令整体移除。
- 主窗口「断链一键修复」入口在文献面板；修复通过 `DocumentModel::replaceAll` 一次提交，**可撤销**。

### 1.3 设置页
- `src/ui/AppSettings.{h,cpp}`：`AppConfig` 集中管理配置与默认路径，基于 `QSettings` 持久化。
- `src/ui/SettingsDialog.{h,cpp}`：
  - Tectonic 路径（留空则自动探测 / 使用 PATH）；
  - 本地文献库 `.bib` 路径（修改后重启生效）；
  - 在线数据源开关（Crossref / arXiv / OpenAlex / PubMed，可全部关闭）；
  - 在线缓存 TTL（0–168 小时）与编译超时（30–1800 秒）；
  - 「恢复默认值」。
- 设置即时生效到主窗口编译参数与文献面板；数据源开关同时重建面板下拉项。

### 1.4 Windows 正式安装包
- `packaging/windows/build_package.ps1`：用 `windeployqt` 部署 Qt6 运行库与插件，打包程序、Tectonic、许可证与文档为 47 MB ZIP。
- `packaging/windows/install.ps1`：安装到 `%LOCALAPPDATA%\PaperStudio`，创建桌面与开始菜单快捷方式，支持 `-InstallDir` 自定义。
- `packaging/windows/uninstall.ps1`：删除快捷方式与安装目录。
- 产物：`packaging/windows/PaperStudio-1.0.0-portable.zip`（36 个条目）。

---

## 2. 验证结果

| 项目 | 结果 |
|---|---|
| 构建 | Qt 6.8.3 + MinGW 13.1 + Ninja，全量构建通过 |
| ctest | **7/7 通过**（新增 `v1`：悬停卡片内容、批量修复替换/移除、设置持久化含“全部关闭在线源”） |
| 安装包 | `build_package.ps1` 生成 ZIP；`install.ps1` 安装到自定义目录成功；`uninstall.ps1` 清理成功 |
| 无 Qt PATH 启动 | 在仅含系统目录的 PATH 下运行安装版 `PaperStudio.exe`，进程正常启动并显示主窗口标题 |
| 包内程序一致性 | ZIP 内 `PaperStudio.exe` 与 `build/PaperStudio.exe` MD5 一致 |

> GUI 自动化截图服务在本轮出现 `BitBlt 句柄无效` 错误，未能完成悬停卡片/设置对话框的截图级交互核验；上述功能由单元测试与代码路径覆盖，安装版启动通过进程状态验证。

---

## 3. 已知限制

- 悬停卡片目前只覆盖**源码视图**；可视化视图为只读渲染骨架，暂不支持 citation 悬停。
- 自动匹配基于 key 字符串相似度，不做语义消歧；结果需用户在预览中确认。
- 安装脚本为 PowerShell 脚本（ASCII 编码），首次运行需 `-ExecutionPolicy Bypass`；未做数字签名。
- `windeployqt` 提示缺少 `dxcompiler.dll/dxil.dll`，仅影响 DirectX 着色器编译，不影响本程序功能。
- 修改文献库路径需重启软件；文献库与设置仍在同一用户目录，未做多项目隔离。

---

## 4. 使用方式

```powershell
# 制作安装包
powershell -ExecutionPolicy Bypass -File packaging\windows\build_package.ps1 -Version 1.0.0

# 解压 ZIP 后安装
powershell -ExecutionPolicy Bypass -File install.ps1

# 卸载
powershell -ExecutionPolicy Bypass -File uninstall.ps1
```

详细说明见 `packaging/windows/README.md`。
