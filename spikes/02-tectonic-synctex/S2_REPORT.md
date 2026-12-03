# S2 技术验证报告：Tectonic 中文编译 + SyncTeX

- 日期：2026-11-28
- 状态：**通过（Python 11/11；C++ s2 测试通过）**
- 环境：Tectonic 0.17.0（MSVC 版，`tools/tectonic/msvc/tectonic.exe`）+ Qt 6.8.3

## 结论

设计方案中 S2 的两个关键点均验证成立：
1. **Tectonic 免安装编译 UTF-8 中文 ctex 文档成功**——无需本地 TeX 发行版，首次运行自动下载所需宏包（约 30 秒），后续编译约 2 秒。
2. **SyncTeX 正反向搜索可用**——从真实编译产物中解析出 230 个定位点，覆盖 19 个源码行，源码行 ↔ PDF 坐标双向定位准确。

## 关键发现与修正

- **Tectonic 0.17 的 `--synctex` 是布尔开关**，不接受 `--synctex=1`（旧版语法），已修正封装。
- **MinGW 版 Tectonic 缺运行库 DLL**（0xC0000135），改用 MSVC 版解决。
- **SyncTeX 记录语义**：`[page,row:line,column` 中，`row` 实为源码行号，`line`/`column` 为 PDF y/x 坐标的 scaled point（÷65536 得 pt）。初版解析器字段顺序搞反，修正后正常。
- **环境/公式行共享锚点歧义**：如 `\begin{equation}` 与公式首行在同一坐标，正向搜索取该行 y 最大点可避开歧义。

## 验证项

| 类别 | 内容 | 结果 |
|---|---|---|
| T13 中文编译 | ctexart + 中文 + 公式 + 交叉引用，生成 46KB PDF | PASS |
| T14 日志解析 | 正常编译 0 error；构造错误日志可定位 `file.tex:15` | PASS |
| T15 SyncTeX | 230 点 / 19 行 / 1 页；正向行 12→PDF(355,472)；反向精确回行 12；5 行往返一致 | PASS |

## 产物

- `python/thesis_s2.pdf`：中文验证 PDF（46 KB）
- `python/thesis_s2.synctex.gz`：SyncTeX 索引（2.7 KB）
- `python/compile_service.py`：编译服务封装（进程调用 + 日志解析）
- `python/synctex.py`：SyncTeX 解析与正反向搜索
- `src/compile/`：C++ CompileService / SyncTexParser（已编译通过）
- `src/preview/`：C++ PdfPreview（Qt6 Pdf 渲染 + 点击反向定位，已编译通过）

## 复现

```bash
python3 spikes/02-tectonic-synctex/python/run_s2.py
```
