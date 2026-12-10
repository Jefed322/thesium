# Thesium 命令向导 2.0 · 融合架构设计

- 版本：v1.0
- 生成时间：2026-12-10
- 输入：`命令向导2.0_设计方案说明.md`（产品方案 / 原型）、本机源码勘察结果
- 适用范围：把命令向导原型的全部能力（表格 / 图片 / 公式 / 引用 + 符号面板）融合进 Thesium 正式软件
- 关键约束：用户已确认公式编辑器采用**原生 Qt 实现**；本机 Qt 6.8.3 未安装 WebEngine / WebChannel

---

## 1. 架构风格与形态选型（含取舍）

| 形态 | 是否采用 | 理由 |
|---|---|---|
| **模块化单体**（Qt 静态库分层） | **采用** | Thesium 已是模块化单体：`paper_core` / `paper_editor` / `paper_compile` / `paper_ui` / `paper_shell` 等静态库分层。命令向导是单体内的一个对话框功能，增量接入成本最低，与现有构建、测试、打包链路完全一致。 |
| 独立进程 / 插件 | 弃选 | 需要跨进程通信与独立生命周期，对一个对话框功能属于过度设计；便携版分发复杂度上升。 |
| WebEngine 内嵌 HTML 原型 | 弃选 | 本机无 WebEngine / WebChannel 模块，需额外安装约 100 MB 依赖；打包体积与部署面扩大；用户已明确选择原生实现。 |

**决策**：沿用模块化单体，命令向导拆分出「纯逻辑层」下沉到 `paper_core`，「界面层」落在 `paper_ui`，保持依赖单向（UI → Core），不新增运行时第三方依赖。

---

## 2. 总体架构图

```mermaid
graph TD
    subgraph UI[paper_ui 界面层]
        MW[MainWindow onCommandWizard] --> CW[CommandWizardDialog QTabWidget]
        CW --> TAB_T[表格页]
        CW --> TAB_I[图片页]
        CW --> TAB_F[公式页]
        CW --> TAB_C[引用页]
        SP[SymbolPanel 8类带注释] --> CW
        CW --> THEME[Theme 令牌 / QSS]
    end

    subgraph CORE[paper_core 纯逻辑层]
        WD[WizardData 生成器<br/>table/image/formula/cite]
        XI[XlsxReader ZIP+XML 读取]
        AST[MathAst 公式结构树]
        TAST[TableAst 表格 AST]
    end

    subgraph BIB[paper_bib 文献层]
        LL[LocalLibrary all/search]
    end

    TAB_T --> WD
    TAB_T --> XI
    TAB_F --> AST
    TAB_T --> TAST
    TAB_C --> LL

    WD --> OUT[generatedLatex 字符串]
    OUT --> ED[SourceEditor 插入光标处]

    classDef ui fill:#EFF6FF,stroke:#2563EB,color:#1E293B;
    classDef core fill:#F5F3FF,stroke:#7C3AED,color:#1E293B;
    classDef bib fill:#ECFDF5,stroke:#059669,color:#1E293B;
    class CW,TAB_T,TAB_I,TAB_F,TAB_C,SP,THEME ui;
    class WD,XI,AST,TAST core;
    class LL bib;
```

**依赖方向（只允许单向）**：`MainWindow → CommandWizardDialog → WizardData / XlsxReader / MathAst → Qt Core/Gui`；文献页额外依赖 `LocalLibrary`。**禁止**：Core 反向依赖 UI；向导逻辑直接调用 `QFileDialog`（文件对话框留在 UI 层，逻辑层只接收已读出的字节 / 路径）。

---

## 3. 技术栈选型（每项：为何选 / 为何不选 / 取舍）

### 3.1 公式编辑器：原生 Qt Widgets 自由输入 + 结构模板

- **为何选**：用户已确认；`QPlainTextEdit` 支持任意 LaTeX 键入与光标定位，配合现有 `MathAst` 解析生成结构树，可复用 12 个结构模板按钮与符号条。零新增依赖，便携包体积不变，可直接构建与真机验证。
- **为何不选**：
  - MathLive + `QWebEngineView` + `QWebChannel`：需安装 WebEngine / WebChannel，约 +100 MB，部署复杂度高，本机不可用。
  - 扩展现有 `FormulaEditorDialog`：它仅有 6 个模板、以树为主视图，自由度与原型差距大，且已被主窗口「可视化编辑公式」占用独立职责，混用会造成语义重叠。
- **取舍**：不是像素级所见即所得（无 KaTeX 排版），但满足核心诉求「自由度不再受限于预设结构」——可键入任意 LaTeX，结构树提供即时反馈。若日后需要 WYSIWYG，可在不改动 `WizardData` 的前提下替换公式页内部实现（见 §11）。

### 3.2 表格导入：CSV / TSV / 粘贴文本原生解析 + XLSX 自研最小读取

- **为何选**：CSV / TSV / 粘贴用 `QString::split` + 引号状态机即可，无依赖。XLSX 本质是 ZIP 容器 + XML，用最小 ZIP 目录解析 + Qt 自带 `qUncompress`（对 raw deflate 前置 4 字节大端长度）即可读取 `sharedStrings.xml` 与 `sheet1.xml`，交付一个「零第三方依赖」的 `XlsxReader`。
- **为何不选**：
  - QXlsx（LGPL）：需引入新库与许可合规审查，便携版需附带 DLL，超出本次范围。
  - 复用 Pandoc 转换链：Pandoc 不产出表格矩阵，且是外部可执行依赖，离线便携版不保证存在。
- **取舍**：自研 reader 只覆盖单元格文本与首行表头探测，不支持公式 / 合并单元格样式；对论文数据表场景足够。解析失败时降级提示用户改用「粘贴文本」。

### 3.3 图片预览：QLabel + QPixmap 缩略图 + 相对路径计算

- **为何选**：`QPixmap::load` 原生支持 PNG / JPG；`QDir::relativeFilePath` 基于当前 .tex 目录计算相对路径，符合 LaTeX 工程惯例；`QImageReader` 读取真实像素尺寸。
- **为何不选**：`QGraphicsView` 场景（缩放 / 拖动）对该对话框属于超出需求的能力。
- **取舍**：PDF 首页预览需 Qt Pdf（已在依赖中），但为控制范围，图片页对 PDF 只显示文件名与「PDF 不预览」提示，LaTeX 生成不受影响。

### 3.4 引用页：复用 LocalLibrary 检索

- **为何选**：`LocalLibrary::all()` / `search()` 已提供文献条目；引用键来自文献库，避免手写错误，与现有文献面板同源。
- **为何不选**：独立维护一份引用列表会造成数据双源与不一致。
- **取舍**：对话框构造时按路径加载一次快照，期间文献库变更需重开对话框刷新；不触发写盘。

### 3.5 主题与样式：沿用 Theme 令牌 + QSS

- **为何选**：`Theme.h` 已有冷灰 + 靛蓝令牌（风格 A 基线），QSS 内嵌于 `theme.qss`，向导只需新增对象名样式，不新造色板，符合 A1 单品牌色规则。
- **为何不选**：为向导单独造一套色板会破坏全局一致性（Nielsen #4）。
- **取舍**：暗色主题由主程序统一切换，向导随全局 palette；无需单独做主题开关。

---

## 4. 项目目录结构

```
E:/2026-11-27-16-46-32/
├── src/core/
│   ├── WizardData.h/.cpp        # 新增：四类 LaTeX 生成器 + CSV/TSV/粘贴解析 + 转义
│   ├── XlsxReader.h/.cpp        # 新增：最小 ZIP + XML 读取（无第三方依赖）
│   ├── MathAst.h/.cpp           # 复用：公式结构树
│   └── TableAst.h/.cpp          # 复用：表格 AST
├── src/ui/
│   ├── CommandWizardDialog.h/.cpp  # 重写：QTabWidget 四页签 + 底部操作栏
│   ├── SymbolPanel.h/.cpp          # 增强：8 类 + 中文注释 + 搜索
│   └── Theme.h                     # 复用：设计令牌
├── resources/styles/theme.qss      # 追加：向导 / 符号面板对象名样式
├── tests/unit/
│   ├── test_editor_interaction_gui.cpp  # 更新：兼容旧 API + 新断言
│   └── test_command_wizard_gui.cpp      # 新增：四类生成 + XLSX + 符号搜索用例
├── CMakeLists.txt                  # 追加：新增源文件与测试目标
└── docs/COMMAND_WIZARD_ARCHITECTURE.md  # 本文档（仓库副本）
```

---

## 5. 模块划分与职责、依赖方向（无重叠、无循环）

| 模块 | 职责 | 依赖 | 禁止依赖 |
|---|---|---|---|
| `paper_core/WizardData` | 纯字符串生成：表格 / 图片 / 公式 / 引用 LaTeX；CSV/TSV/粘贴矩阵解析；`latexEscape` | Qt Core | UI、QFileDialog、LocalLibrary |
| `paper_core/XlsxReader` | 读取 .xlsx 为字符串矩阵；探测表头行 | Qt Core（qUncompress） | UI、网络 |
| `paper_core/MathAst` | 公式结构树解析与序列化 | Qt Core | UI |
| `paper_ui/CommandWizardDialog` | 四页签交互、文件选择、预览、生成触发、插入 | WizardData、XlsxReader、MathAst、Theme、LocalLibrary（引用页） | 直接写 .tex 文件 |
| `paper_ui/SymbolPanel` | 8 类符号展示、中文注释、搜索、选中发信号 | Qt Widgets | WizardData |
| `paper_bib/LocalLibrary` | 文献条目检索（只读快照） | 既有依赖 | UI |

**无职责重叠**：文件对话框只在 UI 层；LaTeX 拼装只在 Core 层；符号数据只在 SymbolPanel。
**无循环**：依赖箭头自上而下，Core 不引用 UI。

---

## 6. 部署拓扑与环境划分

| 环境 | 用途 | 形态 | 差异 |
|---|---|---|---|
| dev | 开发 / 单测 | MinGW 13.1 + Qt 6.8.3，`CMAKE_BUILD_TYPE=Debug` 或 Release | 开启全部测试目标，offscreen 平台跑 GUI 用例 |
| build（本机验证） | 交付前构建 | `build-fix`，MinGW Makefiles，Release | 生成 exe 与测试 exe，`QT_QPA_PLATFORM=offscreen` 跑测试 |
| prod（便携版） | 用户分发 | `Thesium-6.1.5-endnote.2-portable/`，绿色目录 + zip | 仅运行时 DLL 与 exe；向导全部能力内嵌，无外部下载、无 WebEngine |

**发布原则**：向导为追加式功能，不动版本号（`project(PaperStudio VERSION 6.1.5)` 保持），以文档标识 `6.1.5-wizard` 记录；产物名与 CI 保持一致，避免破坏既有 Release 资产。

---

## 7. 可观测性设计（最小方案）

- **日志**：复用现有 `qWarning` / `qInfo` 分类；向导只在「XLSX 解析失败」「图片尺寸读取失败」「文献库加载失败」三类异常打 `qWarning`，附文件路径与错误摘要，**不记录文档全文或文献元数据**。
- **状态反馈**：对话框底部 `wizardStatus`（QLabel）作为用户可见状态通道，覆盖「已识别 N 列 × M 行」「已复制」「已插入」等；错误态用红色令牌 + 文字，不只用颜色（WCAG 1.4.1）。
- **指标 / 链路追踪**：桌面单机工具，无服务端指标与 trace，明确不做；用测试断言替代回归观测。

---

## 8. 配置与密钥管理

- 向导无网络请求、无密钥、无凭据，**不引入任何配置项或环境变量**。
- 文献库路径沿用主程序当前项目路径注入，不硬编码绝对路径。
- 文件选择结果只保留用户显式选中的路径；相对路径基于当前 .tex 目录计算，符合「禁止硬编码」原则。

---

## 9. 第三方依赖与中间件

| 依赖 | 来源 | 许可 | 用途 | 是否新增 |
|---|---|---|---|---|
| Qt 6.8.3 Core / Gui / Widgets | 本机 | LGPLv3 | 全部 UI 与逻辑 | 否 |
| qUncompress | Qt Core 内置 | LGPLv3 | XLSX deflate 解压 | 否（复用） |
| MathAst / TableAst / LocalLibrary | 项目自有 | 项目许可 | 公式 / 表格 / 文献 | 否 |
| MathLive / SheetJS | 原型 vendor | MIT | 仅原型演示 | **不进入正式构建** |

**结论**：正式版零新增第三方运行时依赖。

---

## 10. CI/CD 与发布策略（原则）

- 触发：push / PR 到 main 跑现有 GitHub Actions（Linux / Windows / macOS）。
- 校验：新增 `test_command_wizard_gui` 纳入 CTest；全量 65+ 用例需保持通过。
- 产物：便携 zip 追加向导能力，文件名与 Release tag 不变；新功能为追加式，可随时回滚到 `v6.1.5-endnote.2`。
- 审批：本次仅本地提交；推送 / Release 由用户确认后再执行（沿用既往约定）。

---

## 11. 扩展性边界（当前不做但预留）

- **WYSIWYG 公式排版**：当前为自由 LaTeX 输入 + 结构树；若未来要 KaTeX 级所见即所得，只需替换公式页内部控件，`WizardData::formula()` 接口不变。
- **Excel 富格式**：单元格样式 / 合并单元格暂不读取，`XlsxReader` 以纯文本矩阵为契约，后续可增量扩展而不影响生成器。
- **图片拖入 / 数据库直连**：明确不做；文件选择统一走系统对话框（按用户此前确认）。

---

## 12. 风险与假设

| 风险 / 假设 | 影响 | 缓解 |
|---|---|---|
| 用户机器 Qt 版本低于 6.5 | `qUncompress` 行为差异 | CMake 已要求 6.5+；解析失败降级提示粘贴文本 |
| XLSX 使用非常规压缩 / 加密 | 读取失败 | 捕获异常、给明确错误文案，不外泄堆栈 |
| 原生公式无像素级预览 | 用户可能仍期望 MathLive 效果 | 已在选型说明中确认；结构树 + LaTeX 双重反馈补偿；§11 预留替换点 |
| 文献库很大时加载慢 | 引用页卡顿 | 只用 `all()` 快照 + 搜索过滤，限制显示条目数 |
| 旧测试依赖 `wizardArgument` 等对象名 | 回归失败 | 重写时保留同名控件与 `generatedLatex()` / `regenerate()` API，保持向后兼容 |

---

## 13. ADR 记录

### ADR-001：公式编辑器采用原生 Qt 实现，不引入 WebEngine

- **状态**：已接受（用户 2026-12-10 确认）
- **背景**：原型用 MathLive（MIT）验证自由输入，但 Qt 落地需 `QWebEngineView` + `QWebChannel`，本机未安装且便携包 +约 100 MB。
- **决策**：用 `QPlainTextEdit` 自由输入 + 12 结构模板 + 16 符号条 + `MathAst` 结构树反馈，落地在公式页。
- **后果**：零新增依赖、可立即构建验证；无像素级 WYSIWYG。替换边界见 §11。

### ADR-002：XLSX 用自研最小 ZIP+XML 读取，不引入 QXlsx

- **状态**：已接受
- **背景**：原型用 SheetJS 0.18.5 验证；正式版需离线、零第三方 DLL。
- **决策**：`XlsxReader` 解析 ZIP 中央目录 + `sharedStrings.xml` / `sheet1.xml`，用 `qUncompress` 解压 raw deflate（前置 4 字节大端长度）。
- **后果**：覆盖数据表文本与表头探测；不支持样式 / 公式；失败可降级粘贴文本。

### ADR-003：向导逻辑下沉 paper_core，UI 只做交互

- **状态**：已接受
- **背景**：旧 `CommandWizardDialog` 把生成逻辑写在 UI 的 `regenerate()` 中，难以单测。
- **决策**：新增 `WizardData` 纯逻辑层，四页签生成统一走 `generatedLatex()`；保留旧 API 与对象名向后兼容。
- **后果**：可独立单测四类生成；旧 GUI 用例无需改写即可通过。
