# -*- coding: utf-8 -*-
"""Tectonic 编译服务封装：进程调用 + 日志解析 + 错误定位。

对应 C++ 版 src/compile/CompileService.{h,cpp}。
设计要点：
1. Tectonic 作为独立进程调用（GPL 合规，不链接进主程序）。
2. 强制 UTF-8 输出，捕获 stdout/stderr。
3. 解析 LaTeX 错误为结构化 CompileError（文件/行/消息），供 UI 点击跳转。
4. 编译成功后携带 synctex.gz 路径，供 SyncTexIndex 建立索引。
"""
from __future__ import annotations
import re
import subprocess
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Optional


@dataclass
class CompileError:
    file: str
    line: int
    message: str
    kind: str = "error"  # error | warning


@dataclass
class CompileResult:
    ok: bool
    pdf_path: Optional[str] = None
    synctex_path: Optional[str] = None
    errors: List[CompileError] = field(default_factory=list)
    log: str = ""
    duration_ms: int = 0


# LaTeX 错误行：./file.tex:12: Undefined control sequence.
_ERR_LINE = re.compile(r"^(?:\./)?(.+?\.tex):(\d+):\s*(.+)$")
# 简短警告：LaTeX Warning: ...
_WARN_LINE = re.compile(r"^(LaTeX Warning|Package .* Warning):\s*(.+)$")


def parse_log(log: str) -> List[CompileError]:
    errors: List[CompileError] = []
    for line in log.splitlines():
        line = line.strip()
        m = _ERR_LINE.match(line)
        if m:
            errors.append(CompileError(m.group(1), int(m.group(2)),
                                       m.group(3).strip(), "error"))
            continue
        w = _WARN_LINE.match(line)
        if w:
            errors.append(CompileError("", 0, line, "warning"))
    return errors


class CompileService:
    def __init__(self, tectonic_exe: str | Path, timeout_sec: int = 300):
        self.exe = str(tectonic_exe)
        self.timeout = timeout_sec

    def compile(self, tex_path: str | Path, outdir: str | Path,
                synctex: bool = True) -> CompileResult:
        tex_path = Path(tex_path)
        outdir = Path(outdir)
        outdir.mkdir(parents=True, exist_ok=True)
        cmd = [self.exe, "-X", "compile"]
        if synctex:
            # Tectonic 0.17 起 --synctex 为布尔开关，不接受 --synctex=1
            cmd.append("--synctex")
        cmd += ["--outdir", str(outdir), str(tex_path)]

        import time
        t0 = time.perf_counter()
        try:
            proc = subprocess.run(
                cmd, capture_output=True, text=True,
                encoding="utf-8", errors="replace", timeout=self.timeout)
            log = (proc.stdout or "") + "\n" + (proc.stderr or "")
            ok = proc.returncode == 0
        except subprocess.TimeoutExpired:
            log = f"编译超时（>{self.timeout}s）"
            ok = False
        except FileNotFoundError:
            log = f"找不到 Tectonic 可执行文件：{self.exe}"
            ok = False
        duration = int((time.perf_counter() - t0) * 1000)

        pdf = outdir / (tex_path.stem + ".pdf")
        syn = outdir / (tex_path.stem + ".synctex.gz")
        return CompileResult(
            ok=ok and pdf.exists(),
            pdf_path=str(pdf) if pdf.exists() else None,
            synctex_path=str(syn) if syn.exists() else None,
            errors=parse_log(log),
            log=log[:20000],
            duration_ms=duration,
        )
