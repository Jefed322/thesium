# Third-Party Notices / 第三方声明

本文件随发布包分发，列出需要署名或特别说明的第三方组件。完整许可结论见 `THIRD_PARTY_LICENSES.md`。

## Qt 6

Copyright (c) The Qt Company Ltd. 以 LGPL-3.0 或商业许可分发；动态链接。随包提供 Qt 许可文本与源码获取说明。发布构建通过 `jurplel/install-qt-action` 在 GitHub Actions 中安装，不随源码仓库提交 Qt 二进制。

## Tectonic

Copyright (c) Tectonic Typesetting contributors. Apache-2.0。仅以独立进程调用。发布构建从官方 GitHub Release 下载 `tectonic-0.17.0-x86_64-pc-windows-msvc.zip`，并按官方公布的 SHA-256 `f61ce51f0b0ade1015b7de7ef368541c5424e9756ecbd0d7af97d6d48030845f` 校验后放入 `tools/tectonic/msvc/tectonic.exe`。二进制不进入源码仓库。

## Pandoc

Copyright (c) John MacFarlane. GPL-2.0-or-later。仅以独立进程用于文件级转换与 `pandoc --citeproc` 引用格式化，不链接进核心二进制。发布构建从官方 GitHub Release 下载 `pandoc-3.6.4-windows-x86_64.zip`，解压出 `pandoc.exe`。二进制不进入源码仓库；许可文本 `LICENSE.pandoc.txt` 与 `LICENSE.pandoc.rtf` 随源码保留并随发布包分发。

## CSL 样式

Citation Style Language 样式文件（GB/T 7714-2015、APA、MLA、Chicago、IEEE）依 CSL 项目以 CC-BY-SA 3.0 分发，版权归 CSL 样式贡献者。如随包分发具体 `.csl` 文件，需在本文件逐条补充样式名称、来源 URL 与作者。

## citeproc-js（未随包分发）

Copyright (c) 2009-2019 Frank Bennett. 双许可 CPAL-1.0+ 或 AGPL-3.0+。项目当前**不下载、不分发**该脚本；可选 QJSEngine 后端仅在法务确认 CPAL 分支并由用户自行提供脚本路径后启用，禁止选择 AGPL 分支。

## citeproc-rs（未集成）

Copyright (c) 2018 Cormac Relf, 2019 Corporation for Digital Scholarship. MPL-2.0。仅作为后备方案记录，未集成到产品。

## 其他

Tectonic（Apache-2.0）、LibreOffice（LGPL，独立进程）、 latexdiff（GPL，独立进程）等工具的许可文本随各自分发物提供。
