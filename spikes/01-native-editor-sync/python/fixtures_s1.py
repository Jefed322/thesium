# -*- coding: utf-8 -*-
"""S1 round-trip 测试语料：嵌套环境、新命令、星号变体。"""

# 同名嵌套环境：itemize 套 itemize，是最容易错配的场景
NESTED_SAME = r"""\section{实验设置}
\begin{itemize}
  \item 第一层 A
  \begin{itemize}
    \item 第二层 A1
    \item 第二层 A2 \textbf{加粗}
  \end{itemize}
  \item 第一层 B \cite{key2020}
\end{itemize}
正文继续。
"""

# 不同名嵌套 + 图表标题 + 可选参数
NESTED_MIXED = r"""\begin{figure}[htbp]
  \centering
  \includegraphics[width=0.8\textwidth]{fig/arch.pdf}
  \caption[短标题]{这是一个较长的图标题，含公式 $E=mc^2$ 与引用 \cite{fig2020}}
  \label{fig:arch}
\end{figure}

\begin{table}
  \caption{实验结果}
  \begin{tabular}{ccc}
    a & b & c \\
  \end{tabular}
  \label{tab:result}
\end{table}

如 \ref{fig:arch} 所示。
"""

# 数字与符号密集：验证 SourceMap 字符锚定不错位
SYMBOLS = r"""\chapter{符号与数字}
公式 $a_1 + b_2 = 100\%$，价格 ¥123.45，区间 [0,1]，URL: https://example.com/a_b。
\texttt{code\_x} 与 \textbf{100\% 正确率}。
\begin{align}
  x &= 1 \\
  y &= 2
\end{align}
\end{document}
"""

ALL = {
    "nested_same": NESTED_SAME,
    "nested_mixed": NESTED_MIXED,
    "symbols": SYMBOLS,
}
