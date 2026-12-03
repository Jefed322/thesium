# -*- coding: utf-8 -*-
"""S0 round-trip 测试语料：覆盖受控子集 + 未知宏 opaque 降级。"""

# 基础语料：章节、正文、强调、行内/行间公式、cite、ref、label、注释
BASIC = r"""\chapter{绪论}
随着深度学习的发展，\textbf{自然语言处理}取得了显著进展。

本节讨论 $E = mc^2$ 以及更复杂的公式 $x_i^2 + y_i^2 = z_i^2$。

\begin{equation}
  y = \sum_{i=1}^{n} x_i
\end{equation}

如前文所述，相关研究见 \cite{zhang2023,nature2020}，详见第 \ref{sec:method} 节。
\label{sec:intro}
% 这是一条注释，不应在可视化视图逐字显示
"""

# opaque 语料：未知宏、tikz、未定义环境，必须逐字节无损往返
OPAQUE = r"""\section{方法}
\newcommand{\mycmd}[1]{\textbf{#1} -- #1}
使用自定义宏 \mycmd{测试} 与未知命令 \mystery{a,b}。

\begin{tikzpicture}
  \draw (0,0) -- (1,1);
  \node at (0,0) {A};
\end{tikzpicture}

\begin{myweirdenv}
  arbitrary { content } here
\end{myweirdenv}

正文 \unknownmacro 后面继续。
"""

# 混合语料：真实论文片段规模
MIXED = r"""\chapter{相关理论}
\label{ch:theory}

\section{Transformer 架构}
Vaswani 等人 \cite{vaswani2017attention} 提出了 Transformer，其核心是自注意力机制：
\begin{equation}
  \mathrm{Attention}(Q,K,V) = \mathrm{softmax}\left(\frac{QK^T}{\sqrt{d_k}}\right)V
\end{equation}

\subsection{多头注意力}
多头注意力将输入投影到多个子空间 \cite{devlin2018bert,liu2019roberta}。\textbf{关键点}在于并行计算。

\section{中文文献处理}
中文文献的引用需要特殊处理 \cite{zhangsan2021}。参见 \cref{sec:method}。

\newcommand{\R}{\mathbb{R}}
设 $f: \R^d \to \R$，讨论其收敛性。% 尾注
"""

ALL = {
    "basic": BASIC,
    "opaque": OPAQUE,
    "mixed": MIXED,
}
