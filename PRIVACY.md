# Thesium Privacy Statement

Thesium is a desktop LaTeX editor. The source document (`.tex` / `.bib`) stays in a local folder chosen by the user; the application does not lock user data into a cloud service.

## What the application does by default

- No analytics, telemetry, crash-report upload, advertising SDK, or usage tracking is included.
- No network request is made on startup. The automatic update check is enabled in settings but has an empty manifest URL by default, so it performs no request until a maintainer or user configures one.
- Documents, settings, version history and crash-recovery data are stored locally on the user's machine.

## Network features that require user action or configuration

| Feature | When it connects | What is transmitted |
|---|---|---|
| Online bibliography search (Crossref, arXiv, OpenAlex, PubMed) | Only when the user runs a search in the bibliography panel | The search query submitted by the user, sent directly to the corresponding public API |
| LaTeX compilation (Tectonic) | When the user compiles a document | Tectonic may download openly licensed TeX packages required by the document; no user document content is sent to Thesium-operated servers |
| Update check | Only if an update manifest URL has been configured | A request for the manifest URL; the application downloads the manifest and any update chosen by the user |
| WebDAV / S3 synchronization | Only if the user configures a provider and credentials | Document files exchanged with the endpoint specified by the user |
| Collaboration server | Only if the user configures a server URL | Document operations exchanged with the endpoint specified by the user |

Thesium does not operate any of these external services. Their own privacy terms apply once the user enables them.

## Data retention

Thesium does not retain user data on any server controlled by the project. Local version history and crash-recovery data remain on the user's device until removed by the user.

## Contact

Privacy questions can be reported through the public repository's issue tracker.

---

## 中文摘要

Thesium 是本地桌面 LaTeX 编辑器，不含遥测、统计或崩溃上报。默认配置下启动时不会联网；自动更新检查的清单 URL 默认为空。只有用户主动使用在线文献检索、配置更新源、配置 WebDAV/S3 同步或协作服务器时才会产生网络访问，且数据只发往用户选择或公开的服务端点。文档与版本历史保存在用户本机。
