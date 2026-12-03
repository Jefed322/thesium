# Thesium 路线图（5.5.0 之后）

> 本文件记录本轮明确不实现或仅做降级的能力，避免把路线图误读为已交付功能。

## 6.0.0 候选

- **真实分页 / 完全 WYSIWYG**：当前 A4 纸张是视觉容器，内容变长时向下生长，不做真实分页；与「源码唯一真相 + 无损 opaque 往返」架构冲突，需要独立布局引擎或 TeX 输出回读，本轮不实现。
- **完整 track-changes（写入 .tex）— ✅ 6.0.0 已交付**：`src/core/RevisionCodec` 用 `\tsins{id}{text}` / `\tsdel{id}{text}` 把修订标记写回 canonical 源码，导言区幂等注入 `\providecommand` 保证 Tectonic 直接编译；SourceMap 只显示修订文本并着色（插入蓝/删除红），宏壳不裸露；接受/拒绝/撤销全走 `DocumentModel::applyEdit` 单步可撤销。UI 入口在「校对 → 修订标记…」。单元测试 `revision_codec` 13/13。
- **表格 AST 化与拖拽重排**：5.5.0 的表格单元格编辑是受控源码区间替换，不支持 `\multicolumn`/`\multirow`；导航器也不支持拖拽重排。要支持这些能力需扩展 `IncrementalParser` 与 `SourceMap`。
- **Hunspell / 中文拼写检查**：5.5.0 提供轻量英文词表提示（默认关闭）；中文分词与词典依赖较重，收益需单独评估。

## 已交付能力的边界

- 表格单元格：仅简单 `tabular`；遇到合并单元格、嵌套环境或花括号失衡时拒绝，并提示改用源码。
- 文档比较：按行分块，结构敏感块（表格/公式/宏）禁用自动接受，需手动合并；`.tex` 中不写修订标记。
- 拼写提示：只读标注，不改源码、不改 SourceMap；默认关闭，在 `features/spellCheck` 中开启。
