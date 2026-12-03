# S3 文献链路技术验证报告

日期：2026-11-28
对应设计方案：§4.1 参考文献系统、§6 阶段 0 S3
验证方式：Python 原型 `spikes/03-bibliography/python/run_s3.py`（本机可直接复现）
结果：**43/43 全绿，0 SKIP**（含真实在线 API 调用）

---

## 1. 验证目标与结论

| 目标 | 结论 |
|---|---|
| BibTeX 真源解析的健壮性 | 通过：嵌套花括号、`@string` 宏拼接、多行摘要、注释与引号值均正确处理 |
| citation key 中文场景 | 通过：中文姓氏拼音转写（`张三` → `zhang2023`）、复姓识别、BBT 稳定 key 保留 |
| 去重与合并 | 通过：DOI 归一化识别跨写法的同一文献，字段互补合并并保留来源溯源 |
| Zotero 联动双路径 | 通过：BBT `.bib` 导入保留 key；SQLite 只读导入兼容 Zotero 6 表结构，不修改用户数据库 |
| 在线检索聚合 | 通过：Crossref + arXiv 实测返回结果，归一化/去重/限流/文件缓存生效 |
| 引用插入与断链 | 通过：`\cite` 扫描、多 key 合并、断链 key 与行号定位、悬停标签 |
| 知网/万方合规 | 有书面结论：不做爬虫，走手动导入兜底（见 §5） |

**核心判断**：S3 技术方案可行，可按设计进入 C++ 移植与 MVP 集成。

---

## 2. 测试数据与覆盖

测试语料见 `python/fixtures_s3.py`：

- 中文作者 + 英文作者的混合 BibTeX 条目
- 同 DOI 不同写法的重复条目（`https://doi.org/` 前缀、标题标点差异）
- `@string` 宏 + `#` 拼接的 journal 字段
- 含嵌套 `{LaTeX}` 的跨行 abstract
- Better BibTeX 风格的稳定 key（`Smith2020NatureABC`）
- 最小 Zotero 6 SQLite mock（含已删除条目、中文/英文作者）
- 含 `\cite` / `\citep`、多 key、断链 key 的中文论文片段

---

## 3. 逐项验证结果

### 3.1 BibTeX 解析（5/5）
- 4 条文献全部解析，无解析错误
- `@string{jmlr="..."}` 与 `jmlr # {, Special Issue}` 正确展开
- 多行摘要与内部花括号逐字保留
- 中文作者按 `and` 正确拆分为 3 人

### 3.2 Citation Key（5/5）
- 模板 `${author:lower}${year}`：中文 `张三` → `zhang2023`（取姓氏而非全名）
- 英文作者 `Knuth, Donald E.` → `knuth1984`
- 冲突后缀：`a2020` 已存在 → `a2020a`
- BBT 稳定 key 按启发式识别并保留，导入不破坏既有引用
- 批量生成后全部 key 唯一

### 3.3 本地库（9/9）
- DOI 归一化：去 `https://doi.org/` 前缀、大小写与空白
- 重复条目合并到原 key，空字段（url）被补齐，来源写入 `sources` 溯源字段
- 原子保存 + 旁车 `.paper-meta.json`；重载后条目与 meta 均保留
- 标题搜索与中文关键词搜索命中

### 3.4 Zotero 双路径（7/7）
- 主路径：BBT `.bib` 导入保留稳定 key，标记来源
- 辅路径：SQLite 以 `mode=ro` 只读打开；已删除条目跳过；中文作者、年份截取、DOI 正确导入
- 文件修改时间前后一致，确认未写入用户数据库

### 3.5 引用服务（7/7）
- 扫描 4 处引用（含 `\citep` 与多 key）
- 断链 key `missing2025` 检出，行号 = 4
- 未引用条目单独列出（用于清理提示）
- 插入 `\cite{key}`；光标位于 cite 内时自动合并 key 且光标停在右花括号处
- 悬停标签 `[1,2]`

### 3.6 在线聚合（7/7，实测）
- Crossref：实测返回 6 条聚合结果（含 3 条 Crossref + 3 条 arXiv，去重后）
- arXiv：Atom 解析出 `source_id`（如 `2603.24216v1`）
- 归一化字段完整、跨源去重（DOI/标题指纹）、文件缓存命中
- 限流器按主机最小间隔，避免触发 429

### 3.7 知网/万方（1/1）
- `CnkiManualAdapter.search()` 明确抛出 `NotImplementedError`，提示手动导入
- **合规决策**：不实现爬虫；中文文献以 BBT/Zotero 本地库 + 手动 BibTeX/RIS 导入为主要覆盖路径

---

## 4. 已知限制与取舍

| 限制 | 说明 / 规避 |
|---|---|
| 中文作者拼音 key 依赖 `pypinyin`（Python 原型） | C++ 版改用内置常用姓氏映射表，避免外部依赖；生僻姓降级为 `anon` + 序号 |
| Zotero SQLite 表结构差异 | 原型兼容 Zotero 6 与 7 的 `creators`/`creatorData` 两种作者表；Zotero 升级后需回归 |
| 在线适配器覆盖 | Crossref/arXiv/OpenAlex/PubMed 有公开 API；知网/万方无公开 API，不做爬虫 |
| 缓存一致性 | 文件缓存 TTL 默认 1 小时；用户可手动刷新 |
| BibTeX 语义 | 解析器支持常见写法与宏拼接，不执行完整 BibTeX 宏语言；极少数写法会记 issue 并跳过该条 |

---

## 5. 复现命令

```bash
cd spikes/03-bibliography/python
python3 run_s3.py
```

依赖：`requests`（在线适配器）、`pypinyin`（中文 key）；无 pypinyin 时中文 key 降级但仍可运行本地测试。

---

## 6. 下一步

1. 将原型逻辑移植到 `src/bibliography/` C++ 模块，纳入 CMake 与 ctest。
2. 在 MVP 中接入文献面板：搜索 → 插入引用 → 编译更新 bibliography。
3. v1.0 补齐悬停卡片、断链一键修复、RIS/CSL-JSON 导入与 GB/T 7714 样式。
