#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

echo "[1/2] Generating figures from CSV data..."
python scripts/generate_figures.py

echo "[2/2] Compiling PDF with XeLaTeX + BibTeX..."
latexmk -xelatex -interaction=nonstopmode main.tex

echo "Done: main.pdf"
ls -lh main.pdf
