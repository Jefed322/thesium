$ErrorActionPreference = 'Stop'
Set-Location -Path $PSScriptRoot

Write-Host '[1/2] Generating figures from CSV data...'
python scripts/generate_figures.py
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '[2/2] Compiling PDF with XeLaTeX + BibTeX...'
latexmk -xelatex -interaction=nonstopmode main.tex
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host 'Done: main.pdf'
Get-Item main.pdf | Select-Object FullName, Length
