# 中文核心期刊 LaTeX 论文模板（精简版）

完整、可直接编译的中文核心期刊论文模板：中文正文 + 英文题名/摘要/关键词，GB/T 7714-2015 顺序编码制参考文献，含 10 篇示例文献、3 张图、3 张表、3 个编号公式，以及可复现的原始数据与绘图脚本。

## 目录结构

```
paper-template/
├── main.tex                  % 论文正文（完整结构）
├── references.bib            % 10 条示例参考文献（GB/T 7714 字段）
├── data/
│   ├── sync_latency.csv      % 图2/表2 原始数据：同步延迟
│   ├── fidelity_scores.csv   % 图3 原始数据：结构保真度
│   └── ablation.csv          % 表3 原始数据：消融实验
├── figures/
│   ├── fig1_architecture.pdf/.png   % 系统架构图
│   ├── fig2_sync_latency.pdf/.png   % 同步延迟折线图
│   └── fig3_fidelity.pdf/.png       % 保真度分组柱状图
├── scripts/
│   └── generate_figures.py   % 从 CSV 重新生成全部图片（PDF + PNG）
├── build.ps1 / build.sh      % 一键生成图片并编译 PDF
└── main.pdf                  % 编译产物（如已编译）
```

## 编译方式

要求 TeX Live 2025（或包含 `ctex`、`gbt7714`、`booktabs`、`caption` 的 TeX 发行版）。

Windows PowerShell：

```powershell
.\build.ps1
```

Unix / macOS / Git Bash：

```bash
bash build.sh
```

等价手动命令：

```bash
python scripts/generate_figures.py
xelatex -interaction=nonstopmode main.tex
bibtex main
xelatex -interaction=nonstopmode main.tex
xelatex -interaction=nonstopmode main.tex
```

或使用 latexmk：

```bash
latexmk -xelatex -interaction=nonstopmode main.tex
```

## 论文结构映射

| 模板位置 | 对应规范 |
|---|---|
| 题名/作者/单位/基金与作者简介脚注 | 中文核心期刊首项 |
| 中文摘要 + 关键词 + 中图分类号 + 文献标识码 | GB/T 7713 报道性摘要四要素 |
| 英文题名/摘要/关键词 | 与中文逐句对应 |
| `0 引言` | 漏斗式 5 段：领域→趋势→缺口→证据→方案与贡献 |
| `1 系统总体架构`--`4 实验与分析` | 正文编号章节 |
| `5 结论` | 主要结论 + 局限性 + 未来工作 |
| `参考文献` | GB/T 7714-2015，编号 [1]--[10]，按首次引用排序 |

## 替换成自己的论文

1. 修改 `main.tex` 中的题名、作者、单位、基金与摘要；
2. 按引用先后顺序替换 `references.bib` 条目，保持 `\cite{key}` 的先后即保持编号；
3. 用 `\cite{...}` 引用文献，编号由 `gbt7714-numerical.bst` 自动生成；
4. 修改 `data/*.csv` 后运行 `python scripts/generate_figures.py` 重绘图片；
5. 图题写在 `\caption{}` 中（图题在下），表题写在 `\begin{table}` 后、`\begin{tabular}` 前（表题在上）；
6. 正文中使用 `图~\ref{fig:...}`、`表~\ref{tab:...}`、`式~\eqref{eq:...}` 交叉引用。

## 许可与说明

示例数据为可复现的合成数据，仅用于模板演示；示例文献为真实公开出版物/标准/网页，请按目标期刊要求核对著录格式后使用。
