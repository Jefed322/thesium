#!/usr/bin/env bash
# Thesium v5.0 Linux 打包脚本
# 用法：bash packaging/linux/build_package.sh <version> [build_dir]
# 产物：packaging/linux/Thesium-<version>-linux.tar.gz

set -euo pipefail

VERSION="${1:-6.1.5}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${2:-$ROOT/build}"
OUT_DIR="$ROOT/packaging/linux"
STAGE="$OUT_DIR/stage/Thesium"
TAR="$OUT_DIR/Thesium-${VERSION}-linux.tar.gz"

EXE="$BUILD_DIR/Thesium"
if [ ! -f "$EXE" ]; then
  echo "找不到可执行文件: $EXE（先运行 cmake --build build）" >&2
  exit 1
fi

rm -rf "$STAGE"
mkdir -p "$STAGE/bin"
cp "$EXE" "$STAGE/bin/Thesium"

# v4.1 联调工具
if [ -f "$BUILD_DIR/paperstudio_verify" ]; then
  cp "$BUILD_DIR/paperstudio_verify" "$STAGE/bin/paperstudio_verify"
fi

# 启动脚本
cat > "$STAGE/Thesium.sh" <<'EOF'
#!/usr/bin/env bash
cd "$(dirname "$0")"
exec ./bin/Thesium "$@"
EOF
chmod +x "$STAGE/Thesium.sh"

# Tectonic
if [ -f "$ROOT/tools/tectonic/bin/tectonic" ]; then
  mkdir -p "$STAGE/tools/tectonic/bin"
  cp "$ROOT/tools/tectonic/bin/tectonic" "$STAGE/tools/tectonic/bin/tectonic"
  chmod +x "$STAGE/tools/tectonic/bin/tectonic"
fi

# 文档
mkdir -p "$STAGE/docs"
for f in LICENSE THIRD_PARTY_LICENSES.md README.md V50_REPORT.md QA_ACCEPTANCE_CHECKLIST.md TRIAL_GUIDE.md; do
  [ -f "$ROOT/$f" ] && cp "$ROOT/$f" "$STAGE/docs/$f" || true
done

echo "$VERSION" > "$STAGE/VERSION.txt"

rm -f "$TAR"
tar -czf "$TAR" -C "$STAGE" .
echo "Package created: $TAR"
