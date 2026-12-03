# 5.5.1 中文 500 字论文全流程模拟与问题集合

日期：2026-11-29  
目标：验证用户在 Word/可视化模式下“无法删除文字和引用文献”的问题，并通过模拟手写一篇中文约 500 字论文覆盖完整写作生命周期，汇总软件问题集合。  
执行口径：QtTest 合成键鼠跑全矩阵 → 修复阻断/严重缺陷 → 全量回归 → 真实桌面有限复验 → 打包复验。

## 1. 基线与环境

- 项目：`D:\workbuddy\2026-11-27-16-46-32`（Thesium / PaperStudio，Qt 6.8.3 MinGW，Ninja）。
- 修复前版本：5.5.0；基线 `ctest` **27/27 通过**，但删除类用例为 0，详见 `qa-real/e2e/baseline/ctest_baseline.txt`。
- 素材哈希：`qa-real/e2e/baseline/SHA256SUMS_baseline.txt`；修复前源码/exe 快照：`qa-real/e2e/baseline/snapshot/`。
- 判定符号：✅ 通过 / ❌ 失败 / ⚠️ 部分通过 / ⏭ 跳过或环境限制。

## 2. 失败用例先行（旧代码）

新增 `tests/unit/test_delete_lifecycle.cpp`，8 个实质用例在修复前**全部失败**，日志 `qa-real/e2e/baseline/delete_lifecycle_before.txt`：

| 用例 | 旧代码观察 |
|---|---|
| DEL-01 单字符 Backspace | 字符“复活”，源码未变 |
| DEL-02 选区删 N 字 | 只删 N-1，残留末字 |
| DEL-03 跨 `\cite` 芯片选区 | 引用被连带删除 |
| DEL-04 含芯片文末删除 | 删除被吞 |
| DEL-05 环境末尾删字 | 末字未删，存在外壳误删风险 |
| DEL-06 完整文档文末输入 | `X` 落到 `\end{document}` 之后 |
| DEL-07 清空引用 keys | 生成 `\cite{}` |
| REP-01 单个替换 | 残留末字符，与“全部替换”不一致 |

## 3. 根因与修复

### 3.1 可视化删除映射（BUG-001 / 002 / 004 / 007）

根因位于 `src/editor/VisualEditor.cpp` 的 `mapViewRangeToSource()`：

- `srcRemoved = s1 - s0` 使用“最后一个被删字符的源码偏移”直接作为**右开边界**，漏掉该字符自身，导致删 1 字被吞、删 N 字残留 1 字。
- 上界误用 `m_projToView.size()`（投影坐标）作视图坐标上界。
- 受保护芯片只检查选区两端，跨芯片选区从两端文本绕过保护。
- 文末插入直接取源码末尾，越过 `\end{document}`。

修复：

- `src/core/DocumentModel.h/.cpp` 新增统一入口 `applyProjectionRangeEdit()`：右开区间只用于**受保护节点相交判定**；源码删除长度用 `lastSrc - firstSrc + 1`，避免吞掉 `\begin{...}` / `\end{...}` 等不可见外壳；文末插入钳制到 `\end{document}` 之前。
- `applyViewEdit()` 委托该入口，现有 27 项测试保持兼容。
- `src/editor/VisualEditor.cpp::syncDocumentToSource()` 先把折叠视图坐标映射到投影坐标，再调用统一入口；失败时回滚投影并提示用户使用专用编辑器。
- `src/app/MainWindow.cpp::onVisualReplaceRequested()` 状态文案与“全部替换”统一为“可撤销”。

### 3.2 删除引用（BUG-005 / 008）

- `src/core/NodeEditor.h/.cpp` 新增 `removeNode()`，整条移除 `\cite{...}`，与 `replaceRaw()` 拒绝空片段的安全策略分离。
- `setProperty("keys")` 拒绝空 keys，不再生成 `\cite{}`。
- `src/ui/NodeEditDialog.h/.cpp` 对 cite 节点显示“删除引用”按钮（`objectName=deleteCitationButton`），点击后生成单步可撤销的整节点删除指令；属性错误会禁用 OK 并显示原因。
- `src/bibliography/CitationService.h/.cpp` 的 `HealthReport` 新增 `emptyCitations`，`checkHealth()` 识别历史遗留空引用；`MainWindow` 状态栏与修复对话框显示空引用提示。

## 4. 全流程模拟结果

工具：`tools/paper_write_e2e/main.cpp`、`tools/paper_write_e2e/steps.json`，CMake 目标 `paper_write_e2e`（CTest 标签 `e2e`）。

输出目录：`qa-real/e2e/run_20261129_221534/`

- 27 张步骤截图：`steps/01.png` … `steps/27.png`
- 结构化结果：`result.json`（**25 PASS / 0 FAIL / 2 SKIP**）
- 运行日志：`capture.log`
- 最终源码：`final.tex`（SHA-256 `15cad03acbd4f358...`，详见 `SHA256SUMS.txt`）
- 编译产物：`final.pdf`、`compile.log`（Tectonic 退出码 0）
- 论文正文：中文约 **546 字**，含英文术语、2 条引用、公式、表格单元格编辑、图片与交叉引用。

覆盖操作：新建/打开、中文 IME 提交、英文混排、Backspace/Delete/选区删除、跨芯片选区保护、撤销重做、标题 1–6、加粗斜体、对齐/列表/行距/段间距、查找替换、字数统计、引用插入/悬停/删除/断链修复、公式/图表/表格/交叉引用、模式切换逐字对照、保存、编译、失衡括号、导言区保护、隐藏外壳保护、关闭提示。

两项 SKIP：PDF 鼠标交互留待真实桌面；未保存关闭提示为既有已知限制，不计新缺陷。

## 5. 真实桌面复验（有限）

- ✅ 真实桌面启动 Thesium 5.5.1-dev（先以完整 PATH 启动，解决独立桌面按名称启动找不到 `Qt6WebSockets.dll` 的环境问题）。
- ✅ 通过 Ctrl+O 与文件对话框打开 `qa-real/e2e/real/paper_real.tex`，标题显示 `Thesium · paper_real.tex`。
- ✅ 确认处于 Word/可视化模式，Ribbon、A4 纸张、左侧七类导航、正文与 `[alpha2020]` / `[beta2021]` 引用芯片均可见；文献面板显示对应条目。
- 证据：`qa-real/e2e/real/desktop_04_loaded.png`、`desktop_07_clean.png`。
- ⚠️ 进一步真实键盘删除/撤销/引用删除时，桌面会话反复弹出通知中心/小组件/WPS 云面板并抢走键盘焦点，无法取得可信的删除前后对比截图；按计划降级为环境限制，不宣称这些步骤已真机视觉通过。相关受限截图保留为 `desktop_08_deleted.png` … `desktop_11_postmsg_undone.png`。
- 纪律：全程未使用 Ctrl+A / Ctrl+S；未切换到源码模式手动编辑；测试素材未保存写回。

## 6. 问题集合

| ID | 问题 | 严重性 | 状态 | 证据 |
|---|---|---|---|---|
| BUG-001 | 可视化模式删 1 字被完全吞掉 | 阻断 | ✅ 已修复 | DEL-01；`git`/快照对比见 `DocumentModel.cpp` |
| BUG-002 | 选区删 N 字残留最后 1 字 | 阻断 | ✅ 已修复 | DEL-02、DEL-05、REP-01 |
| BUG-003 | 跨“文本 + 引用芯片 + 文本”选区误删引用 | 阻断 | ✅ 已修复（整体拒绝并提示） | DEL-03；e2e step 07 |
| BUG-004 | 含芯片文档靠近文末删除越界被吞 | 严重 | ✅ 已修复 | DEL-04 |
| BUG-005 | 清空 citation keys 生成 `\cite{}` 空引用 | 严重 | ✅ 已修复 | DEL-07；e2e step 17 |
| BUG-006 | 查找替换“单个替换”残留末字符 | 严重 | ✅ 已修复 | REP-01；e2e step 13 |
| BUG-007 | 完整文档文末输入落到 `\end{document}` 之后 | 严重 | ✅ 已修复 | DEL-06 |
| BUG-008 | 用户无法直接删除引用；无专用删除入口 | 严重 | ✅ 已修复（cite 专用按钮） | e2e step 17；`deleteCitationButton` |
| BUG-009 | 删除/替换提示可能被后续状态刷新覆盖 | 一般 | ⚠️ 观察项，未单独改 | `VisualEditor.cpp::messageRequested` |
| BUG-010 | `contentsChanged` 丢弃变更参数，只能全量 diff | 一般 | ⚠️ 重构后仍保留 | `VisualEditor.cpp:500-506` |
| BUG-011 | IME 提交守卫依赖 `m_imeComposing` 间接控制 | 一般 | ⚠️ 保留 | `VisualEditor.cpp::inputMethodEvent` |
| BUG-012 | 关闭应用无未保存提示 | 一般 | ⏭ 已知限制 | `FEATURE_LIST_AND_VERIFICATION.md` |
| BUG-013 | 撤销后标题栏星号不清除 | 一般 | ⏭ 已知限制 | 第 12 节观察项 |

不列入新缺陷的能力边界：`docs/ROADMAP.md` 中的真实分页/完全 WYSIWYG、完整 track-changes 写入 `.tex`、表格 AST 化、中文拼写检查、复杂表格拒绝回退源码；发布签名与公网 releases 停留 5.2.0 属发布层面缺口。

## 7. 回归结论

- 修复后 `ctest --test-dir build --output-on-failure`：**29/29 通过**（原 27 项 + `delete_lifecycle` + `paper_write_e2e`），最终日志 `qa-real/e2e/ctest_final_551.txt`；中间修复节点日志 `qa-real/e2e/ctest_after_fix.txt`（28/28）。
- 全流程模拟：**25 PASS / 0 FAIL / 2 SKIP**，PDF 编译成功。
- 真实桌面：启动、打开、可视化模式与芯片可见性通过；键盘删除类操作因桌面焦点干扰降级为环境限制。
- 结论：用户报告的“无法删除文字和引用文献”已在源码与 Widget 级得到修复与覆盖；删除类缺陷不再属于未知风险。建议后续人工在稳定桌面会话中补一次纯手工删除手感确认。

## 8. 交付包

- `packaging/windows/Thesium-5.5.1-portable.zip`，同时归档到 `qa-real/Thesium-5.5.1-portable.zip`。
- 大小：98,218,542 字节；条目：58；包内 `VERSION.txt=Thesium 5.5.1`。
- SHA-256：`80381546a41f7e4c4d094a16f3d0bbefba5d5554a15bb31ef4a4c5372fa53e06`（详见 `qa-real/e2e/SHA256SUMS_5.5.1.txt`）。
- stage 可执行文件与 `build/Thesium.exe` 哈希一致：`8a0c7feece9c2c43b998b217f4667b047fd2f38ef5866fbb95b0389365b7ce68`；离屏冒烟持续运行至 8 秒超时（退出码 124，预期）。
- 公网与云端 releases 按既有约定未更新，仍停留 5.2.0；正式代码签名仍缺失。
