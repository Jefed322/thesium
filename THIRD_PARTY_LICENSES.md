# 第三方组件许可清单

发布前必须复核本清单。原则：核心二进制禁止链接 AGPL / 非商用许可组件；GPL 工具仅以独立进程调用。

| 组件 | 用途 | 许可 | 集成方式 | 合规结论 |
|---|---|---|---|---|
| Qt 6（Core/Widgets/Pdf/Network/Sql/Concurrent） | UI / 预览 / 网络 / 存储 | LGPL-3.0 或商业许可 | 动态链接，遵守 LGPL 动态链接条款 | 可用；发布时随附 Qt 许可与源码获取说明 |
| Tectonic | 默认 LaTeX 编译引擎 | Apache-2.0（引擎），其下载的 TeX 包各自许可 | 独立进程调用 | 可用；不链接进核心 |
| TeX Live / MiKTeX | 可选本地引擎 | GPL 等 | 独立进程调用 | 可用；保持进程隔离 |
| Pandoc 3.6.4 | Word ↔ LaTeX 文件转换（有损） | GPL-2.0-or-later | **随包分发 `tools/pandoc/windows/pandoc.exe`，独立进程调用，不链接进核心**；随附 `LICENSE.pandoc.txt` / `LICENSE.pandoc.rtf` 与源码 URL `https://github.com/jgm/pandoc` | 可用；符合 GPL 独立进程与许可随附要求 |
| latexdiff | 版本差异 | GPL 等 | 独立进程调用 | 可用 |
| Poppler（若 QtPdf 不足时备选） | PDF 渲染 | GPL-2.0 | 独立进程或动态链接评估 | 谨慎；优先使用 QtPdf |
| pandoc --citeproc | 完整 CSL 引用格式化 | GPL-2.0-or-later | 独立进程调用（默认 CSL 后端），不链接进核心 | 可用；与现有 Pandoc 转换同一进程边界 |
| citeproc-js | 可选 QJSEngine CSL 后端 | **CPAL-1.0+ 或 AGPL-3.0+ 双许可**（上游 LICENSE 确认） | **不下载、不随源码分发**；仅在法务确认 CPAL 分支后由用户外部提供脚本，并开启 `PAPERSTUDIO_ENABLE_QJSENGINE` | **法务门禁**：禁止选择 AGPL 分支；未确认前默认关闭 |
| citeproc-rs | 后备 Rust CSL 引擎 | MPL-2.0 | 仅记录为后备；上游自述 work-in-progress 且无 C FFI | 暂不集成 |
| CSL 样式文件（GB/T 7714、APA、MLA、Chicago、IEEE） | 引用样式 | CC-BY-SA 3.0 | 如随包分发需逐文件署名并列入 NOTICE | 可用；需署名 |
| KaTeX（可选公式渲染） | MathObject SVG 渲染 | MIT | 若启用需外部提供并登记 | 可用；未内置 |

## 明确禁止

- **Oleafly 及任何 AGPL-3.0 项目代码**：仅参考产品形态，禁止复用实现。
- **Lattice 中带非商用限制的组件**：不引入。
- **任何来源不明、许可不明的宏包 / 模板**：需逐个登记后方可内置。

## 发布前检查清单

- [ ] 依赖树扫描（CMake/包管理器产出）与本清单比对
- [ ] 内置模板、`.cls`/`.sty`、字体文件的再分发许可逐项确认
- [ ] 中文字体（如思源宋体/黑体）按 SIL OFL 随附许可
- [ ] 生成 `NOTICE` 文件随安装包分发
