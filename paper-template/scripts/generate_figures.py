#!/usr/bin/env python3
"""Reproducible figure generation for the LaTeX paper template.

Reads CSV files from ../data and writes vector PDF plus 300 dpi PNG
versions of every figure into ../figures. Requires matplotlib and numpy.
"""
from __future__ import annotations

import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data"
FIG = ROOT / "figures"
FIG.mkdir(exist_ok=True)

COLORS = {
    "baseline": "#E41A1C",
    "incremental": "#377EB8",
    "ours": "#4DAF4A",
}


def save(fig: plt.Figure, name: str) -> None:
    """Save one figure as vector PDF and review PNG."""
    pdf = FIG / f"{name}.pdf"
    png = FIG / f"{name}.png"
    fig.savefig(pdf, format="pdf", bbox_inches="tight", pad_inches=0.05)
    fig.savefig(png, format="png", dpi=300, bbox_inches="tight", pad_inches=0.05)
    plt.close(fig)
    print(f"generated: {pdf.name}, {png.name}")


def read_csv(name: str) -> list[dict[str, str]]:
    with (DATA / name).open(newline="", encoding="utf-8-sig") as fh:
        return list(csv.DictReader(fh))


def architecture() -> None:
    fig, ax = plt.subplots(figsize=(6.4, 2.5))
    ax.set_xlim(0, 7.0)
    ax.set_ylim(0, 1.15)
    ax.axis("off")

    blocks = [
        (0.05, 0.62, 1.05, 0.34, "LaTeX\nsource"),
        (1.45, 0.62, 1.20, 0.34, "Incremental\nparser"),
        (3.00, 0.62, 1.15, 0.34, "Document\nmodel"),
        (4.50, 0.62, 1.35, 0.34, "Bi-projection\ncontroller"),
        (6.20, 0.62, 0.75, 0.34, "Word\nview"),
        (3.00, 0.10, 1.15, 0.30, "Source map"),
        (4.50, 0.10, 1.35, 0.30, "CSL engine"),
        (6.20, 0.10, 0.75, 0.30, "PDF"),
    ]
    for x, y, w, h, label in blocks:
        patch = FancyBboxPatch(
            (x, y),
            w,
            h,
            boxstyle="round,pad=0.02,rounding_size=0.03",
            facecolor="#F2F2F2",
            edgecolor="#333333",
            linewidth=0.8,
        )
        ax.add_patch(patch)
        ax.text(x + w / 2, y + h / 2, label, ha="center", va="center", fontsize=8.2)

    arrows = [
        ((1.10, 0.79), (1.45, 0.79), False),
        ((2.65, 0.79), (3.00, 0.79), False),
        ((4.15, 0.79), (4.50, 0.79), False),
        ((5.85, 0.79), (6.20, 0.79), False),
        ((3.58, 0.62), (3.58, 0.40), False),
        ((5.18, 0.40), (4.52, 0.78), True),
        ((6.57, 0.62), (6.57, 0.40), True),
    ]
    for start, end, dashed in arrows:
        ax.add_patch(
            FancyArrowPatch(
                start,
                end,
                arrowstyle="-|>",
                mutation_scale=9,
                linewidth=0.9,
                color="#444444",
                linestyle="--" if dashed else "-",
            )
        )

    ax.text(3.5, 1.06, "Source-of-truth synchronization pipeline", ha="center", fontsize=9.5)
    save(fig, "fig1_architecture")


def sync_latency() -> None:
    rows = read_csv("sync_latency.csv")
    sizes = [int(r["size_kb"]) for r in rows]
    x = np.arange(len(sizes))
    series = [
        ("full_reparse_ms", "Full reparse", COLORS["baseline"], "-", "o"),
        ("incremental_ms", "Incremental", COLORS["incremental"], "-", "s"),
        ("ours_ms", "Ours", COLORS["ours"], "-", "^"),
    ]
    fig, ax = plt.subplots(figsize=(6.2, 3.0))
    for key, label, color, ls, marker in series:
        y = [float(r[key]) for r in rows]
        ax.plot(x, y, color=color, linestyle=ls, marker=marker, linewidth=1.8 if label == "Ours" else 1.3,
                markersize=4.5, label=label)
        if label == "Ours":
            for xi, yi in zip(x, y):
                ax.annotate(f"{yi:.0f}", (xi, yi), textcoords="offset points", xytext=(0, 6),
                            ha="center", fontsize=7.5, color=color)
    ax.set_xticks(x)
    ax.set_xticklabels([str(s) for s in sizes])
    ax.set_xlabel("Document size (KB)", fontsize=9)
    ax.set_ylabel("Sync latency (ms)", fontsize=9)
    ax.tick_params(labelsize=8)
    ax.grid(axis="y", linewidth=0.4, alpha=0.4)
    ax.legend(fontsize=8, loc="upper left", frameon=False)
    fig.tight_layout()
    save(fig, "fig2_sync_latency")


def fidelity_scores() -> None:
    rows = read_csv("fidelity_scores.csv")
    labels = [r["structure"] for r in rows]
    keys = [("baseline", "Baseline", COLORS["baseline"]),
            ("approx", "Approx", COLORS["incremental"]),
            ("ours", "Ours", COLORS["ours"])]
    x = np.arange(len(labels))
    width = 0.26
    fig, ax = plt.subplots(figsize=(6.2, 3.1))
    for i, (key, label, color) in enumerate(keys):
        values = [float(r[key]) for r in rows]
        bars = ax.bar(x + (i - 1) * width, values, width, label=label, color=color,
                      edgecolor="#333333", linewidth=0.4)
        if key == "ours":
            for bar, value in zip(bars, values):
                ax.text(bar.get_x() + bar.get_width() / 2, value + 1.2, f"{value:.1f}",
                        ha="center", va="bottom", fontsize=7.2, color=color)
    ax.set_ylabel("Fidelity score", fontsize=9)
    ax.set_ylim(0, 108)
    ax.set_xticks(x)
    ax.set_xticklabels(labels, rotation=22, ha="right", fontsize=8)
    ax.tick_params(axis="y", labelsize=8)
    ax.grid(axis="y", linewidth=0.4, alpha=0.4)
    ax.legend(fontsize=8, loc="upper center", bbox_to_anchor=(0.5, 1.16), ncol=3, frameon=False)
    fig.tight_layout()
    save(fig, "fig3_fidelity")


if __name__ == "__main__":
    architecture()
    sync_latency()
    fidelity_scores()
