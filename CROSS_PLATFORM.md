# PaperStudio v5.0 跨平台说明

v4.1 之前仅 Windows 优先；v5.0 增加 macOS 与 Linux 的构建、测试与打包路径。
核心代码保持 Qt 6 纯 Widgets，平台差异集中在**可执行文件路径探测**与**打包脚本**。

## 一、平台支持矩阵

| 平台 | 构建 | 测试 | 打包产物 | 编译器 / Qt | 状态 |
|---|---|---|---|---|---|
| Windows 11/10 | CMake+Ninja | ctest 全量 | `PaperStudio-5.0.0-portable.zip` | MinGW 13.1 / Qt 6.8.3 mingw_64 | 主力，已验证 |
| macOS 13+ (Apple Silicon) | CMake+Ninja | ctest 全量 | `PaperStudio-5.0.0-macos.zip`（.app bundle） | clang / Qt 6.8.3 clang_64 | CI 流水线（需实机验收） |
| Ubuntu 24.04 | CMake+Ninja | ctest（QT_QPA_PLATFORM=offscreen） | `PaperStudio-5.0.0-linux.tar.gz` | gcc / Qt 6.8.3 gcc_64 | CI 流水线（需实机验收） |

## 二、平台差异处理

1. **Tectonic 可执行文件**：`MainWindow::resolveTectonicPath()` 按平台选择打包路径：
   - Windows：`tools/tectonic/msvc/tectonic.exe`
   - macOS / Linux：`tools/tectonic/bin/tectonic`
   - 三者都支持 `PAPERSTUDIO_TECTONIC` 环境变量覆盖，最后回退到 PATH 中的 `tectonic`。
   - macOS 另探测 Homebrew 路径（`/opt/homebrew/bin`、`/usr/local/bin`）。
2. **更新包安装**：`UpdateChecker::install()` 支持 `.exe`/`.msi`（Windows）、`.dmg`（macOS）、
   `.AppImage` 与可执行文件（Linux），以及 `.zip`/`.tar.gz`/`.xz` 压缩包（打开所在目录）。
3. **配置目录**：全部走 `QStandardPaths`，不硬编码 `%LOCALAPPDATA%`。
4. **协作**：WebSocket 为默认通道，HTTP 轮询保留为降级路径，跨平台行为一致。

## 三、CI 工作流

- `.github/workflows/ci.yml`：Windows（push/PR）
- `.github/workflows/macos.yml`：macOS（push/PR）
- `.github/workflows/linux.yml`：Ubuntu（push/PR）
- `.github/workflows/release.yml`：Windows 标签发布（签名 + Release）

每个工作流都执行：配置 → 构建 → `ctest --output-on-failure` → 打包 → 上传工件。
Linux 无显示器，测试时设置 `QT_QPA_PLATFORM=offscreen`。

## 四、本地构建命令

Windows（本机已验证）：

```bash
export PATH="/d/Qt/6.8.3/mingw_64/bin:/d/Qt/Tools/mingw1310_64/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="D:/Qt/6.8.3/mingw_64" \
  -DCMAKE_CXX_COMPILER="D:/Qt/Tools/mingw1310_64/bin/g++.exe"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

macOS：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$QT_ROOT_DIR" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
bash packaging/macos/build_package.sh 5.0.0
```

Linux：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_ROOT_DIR"
cmake --build build --parallel 4
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
bash packaging/linux/build_package.sh 5.0.0
```

## 五、已知限制与风险

1. 本机只有 Windows + MinGW 工具链，**macOS / Linux 产物由 CI 生成，尚未在实机人工验收**。
   如 CI 因环境差异失败，需要按日志调整（尤其是 Qt 插件与系统库依赖）。
2. macOS 代码签名与公证（notarization）未配置；产物为未签名 `.app`，首次打开需右键 → 打开。
3. Linux 未制作 AppImage/Flatpak，仅提供 tar.gz；不同发行版的 glibc 兼容性需注意。
4. Tectonic 在 macOS/Linux 用 Homebrew 或官方脚本安装；离线机器上需手动放到 `tools/tectonic/bin/`。
