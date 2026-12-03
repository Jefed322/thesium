#!/usr/bin/env bash
# PaperStudio v5.0 macOS 打包脚本
# 用法：bash packaging/macos/build_package.sh <version> [app_path]
# 产物：packaging/macos/PaperStudio-<version>-macos.zip

set -euo pipefail

VERSION="${1:-5.0.0}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
APP_PATH="${2:-$ROOT/build/PaperStudio.app}"
OUT_DIR="$ROOT/packaging/macos"
STAGE="$OUT_DIR/stage/PaperStudio"
ZIP="$OUT_DIR/PaperStudio-${VERSION}-macos.zip"

if [ ! -d "$APP_PATH" ]; then
  echo "找不到 app bundle: $APP_PATH（先运行 cmake --build build）" >&2
  exit 1
fi

rm -rf "$STAGE"
mkdir -p "$STAGE"
cp -R "$APP_PATH" "$STAGE/PaperStudio.app"

# 可选：打包 Tectonic（brew 安装的在 tools/tectonic/bin）
if [ -f "$ROOT/tools/tectonic/bin/tectonic" ]; then
  mkdir -p "$STAGE/tools/tectonic/bin"
  cp "$ROOT/tools/tectonic/bin/tectonic" "$STAGE/tools/tectonic/bin/tectonic"
fi

# 文档
DOCS="$STAGE/PaperStudio.app/Contents/Resources/docs"
mkdir -p "$DOCS"
for f in LICENSE THIRD_PARTY_LICENSES.md README.md V50_REPORT.md QA_ACCEPTANCE_CHECKLIST.md TRIAL_GUIDE.md; do
  [ -f "$ROOT/$f" ] && cp "$ROOT/$f" "$DOCS/$f" || true
done

echo "$VERSION" > "$STAGE/VERSION.txt"

rm -f "$ZIP"
(cd "$STAGE" && zip -r -q "$ZIP" .)
echo "Package created: $ZIP"
