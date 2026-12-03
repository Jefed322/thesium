# PaperStudio / Thesium 协作服务端 v5.7

Python 3 + aiohttp + SQLite 实现，兼容 v4.0 客户端的 HTTP 协作契约，并提供 v5.7 WebSocket 实时协作通道（快照 CAS、增量分页、presence TTL、房间治理、token 热加载与审计）。

## 启动

```bash
pip install -r server/requirements.txt

# 仅初始化数据库（可选，启动时也会自动建表）
python -m server.app --init-db --data-dir ./collab-data

# 启动服务（默认 0.0.0.0:8787）
python -m server.app --host 0.0.0.0 --port 8787 --data-dir ./collab-data

# 直接运行脚本
python server/app.py --port 8787 --tokens-file ./collab-tokens.json
```

Docker：

```bash
cd server
docker compose up -d --build
```

## 环境变量

| 变量 | 默认值 | 说明 |
| --- | --- | --- |
| `PAPERSTUDIO_COLLAB_DATA` | `./collab-data` | SQLite 数据目录，自动创建 |
| `PAPERSTUDIO_COLLAB_TOKENS` | 空 | token 权限配置；为空时允许匿名读写（仅开发模式） |
| `PAPERSTUDIO_COLLAB_TOKENS_FILE` | `./collab-tokens.json` | JSON token 文件；按 mtime 热加载 |
| `PAPERSTUDIO_PRESENCE_TTL_MS` | `90000` | presence 活跃窗口；超时记录默认不返回并定时清扫 |
| `PAPERSTUDIO_MAX_OPS_PER_ROOM` | `50000` | 单房间保留的未压缩 ops 上限，超出返回 413 |
| `PAPERSTUDIO_MAX_SNAPSHOT_BYTES` | `8388608` | 单份快照文本上限，超出返回 413 |
| `PAPERSTUDIO_AUTH_MAX_FAILURES` | `10` | 同一来源认证失败阈值 |
| `PAPERSTUDIO_AUTH_FAILURE_WINDOW_SEC` | `60` | 认证失败计数窗口（秒） |

命令行参数 `--host`、`--port`、`--data-dir`、`--tokens-file`、`--presence-ttl` 会覆盖相应默认值。

## HTTP API

所有接口返回 JSON，错误返回 `{"error": "..."}`。`/api/health` 无需认证；其余接口按 token 鉴权。

| 方法 | 路径 | 请求体 / 查询参数 | 响应 |
| --- | --- | --- | --- |
| GET | `/api/health` | - | `{"status":"ok","version":"5.7.0","presenceTtlMs":...,"limits":{...}}` |
| POST | `/api/presence` | `{"userId","displayName","color","filePath","cursorPos","anchorPos","lastSeenMs"[, "doc"]}` | `{"status":"ok"}` |
| GET | `/api/presence` | `?doc=<docId>[&includeStale=1]` | presence 数组；`includeStale` 仅 admin |
| POST | `/api/ops` | `{"doc","userId","ops":[CrdtOperation...]}` | `{"seq":N,"latestSeq":N}`；超配额 413 |
| GET | `/api/ops` | `?doc=<docId>&since=<seq>[&limit=N]` | `{"ops":[...],"latestSeq":N,"hasMore":bool}` |
| POST | `/api/snapshot` | `{"doc","userId","text","baseSeq"}` | `{"status":"ok","seq":N}`；基线过期 409 |
| GET | `/api/snapshot` | `?doc=<docId>` | `{"text":"...","seq":N}` |
| GET | `/api/rooms` | - | **admin**：`{"rooms":[{doc,ops,presence,snapshotSeq,...}]}` |
| DELETE | `/api/rooms/{doc}` | - | **admin**：归档 JSONL 后删除；幂等 |
| GET | `/api/metrics` | - | **admin**：房间/ops/presence/连接数/库大小/运行时长 |
| GET | `/api/audit` | `?doc=<docId>&limit=N` | **admin**：审计事件数组 |

说明：

- `POST /api/presence` 不传 `doc` 时，v4 客户端退化为用 `userId` 作为房间名。
- `POST /api/ops` 为批次中每个操作分配独立递增 seq；`GET /api/ops` 每个 op 自带 `seq`，`limit` 上限 10000。
- **快照乐观锁**：`baseSeq` 必须等于服务端当前 `latestSeq`；成功后在同一事务内删除 `seq <= baseSeq` 的 ops（压缩），因此快照之后 `GET /api/ops?since=0` 只返回尾部增量，`latestSeq` 仍为快照 seq。
- 快照冲突返回 `409 {"error":"stale baseSeq","latestSeq":N}`，客户端应重新拉取快照/增量。
- `CrdtOperation` 字段：`kind`（insert/delete）、`id`、`site`、`counter`、`parent`、`parentSite`、`parentCounter`、`text`、`siteCounter`。服务端原样透传。

## WebSocket 协议

连接：`/ws?doc=<docId>&userId=<uid>&since=<seq>&token=<token>`，token 也可用 `Authorization: Bearer <token>`。心跳由 aiohttp 自动处理（20 秒 ping/pong）。

连接建立后服务端立即发送：

```json
{"type":"hello","seq":12,"presence":[...],"snapshot":{"text":"...","seq":5},
 "ops":[...],"hasMore":false,"presenceTtlMs":90000}
```

`hello` 的含义：

- `snapshot`：当前快照及其 seq；客户端应以其为 CRDT 基线。
- `ops`：`seq > max(since, snapshot.seq)` 的尾部增量，单页最多 2000 条。
- `hasMore=true` 时客户端继续发送 `{"type":"hello","since":<最后一条 op seq>}` 分页拉取。

客户端可发送：

| 消息 | 说明 |
| --- | --- |
| `{"type":"ops","ops":[...],"ack":true}` | 提交操作；服务端分配 seq、持久化并广播。`ack=true` 时回 `{"type":"ack","seq":N}` |
| `{"type":"snapshot","text":"...","baseSeq":N}` | 上传快照；成功后回 `{"type":"snapshot","seq":N,"from":uid}`，并向其他连接广播带 `text` 的快照通知 |
| `{"type":"hello","since":N,"limit":N}` | 补发增量：`{"type":"ops","ops":[...],"seq":latestSeq,"hasMore":bool}` |
| `{"type":"presence",...}` | 更新 presence，广播最新 presence 数组 |
| `{"type":"leave"}` | 主动清理该用户 presence |

错误消息：

- 快照基线过期：`{"type":"error","code":"stale_snapshot","latestSeq":N,"error":"stale baseSeq"}`，客户端应重置基线后重同步。
- 配额超限：`{"type":"error","code":"quota","error":"..."}`。
- 只读 token 写操作返回 `{"type":"error","error":"read-only token"}`。

其他客户端上传快照时，广播消息包含 `text`，接收方必须用该文本重置本地 CRDT 基线；否则服务端已压缩的旧 ops 会让两端状态分叉。

房间即 `docId`，跨房间的 ops / presence / snapshot 完全隔离。同一用户多连接时，最后一个连接断开才清理 presence。

## 权限配置

环境变量格式：`token:权限:房间1,房间2;token2:权限:*`

- 权限：`readwrite`（读写）、`readonly`（只读）、`admin`（所有房间读写 + 管理接口）。别名 `rw` / `ro` 也支持。
- 房间支持 `*` 通配符；admin 自动拥有所有房间权限。
- 非法或缺失 token → 401；无房间权限或 readonly 写操作 → 403；token 过期 → 401 `token expired`。

JSON token 文件（`PAPERSTUDIO_COLLAB_TOKENS_FILE`）：

```json
{
  "tokens": [
    {"token": "alice", "permission": "readwrite", "rooms": ["thesis-A"], "name": "Alice"},
    {"token": "bob", "permission": "readonly", "rooms": ["*"]},
    {"token": "root", "permission": "admin", "rooms": ["*"], "expiresAt": 1767225600}
  ]
}
```

- `expiresAt` 为 Unix 秒（也接受毫秒）；缺省或 0 表示不过期。
- 文件按 mtime 热加载；文件条目覆盖环境变量中的同名 token。
- 认证失败限流：同一来源在窗口内失败超过阈值后返回 429；合法 token 不受失败计数影响，避免共享出口被永久锁死。
- 未配置任何 token 时为开发模式，允许匿名读写并打印警告。

示例：

```bash
export PAPERSTUDIO_COLLAB_TOKENS='alice:readwrite:thesis-A,thesis-B;bob:readonly:*;root:admin:*'
python -m server.app
```

## 持久化与治理

数据目录默认 `./collab-data`，数据库文件 `collab.sqlite3`（WAL 模式）。表结构：

- `rooms(doc_id, created_at)`
- `ops(id, doc_id, seq, user_id, payload, created_at)`
- `snapshots(doc_id, text, seq, updated_at)`
- `presence(doc_id, user_id, payload, last_seen)`
- `audit(id, doc_id, user_id, action, detail, created_at)`

seq 按 doc 独立递增，从已持久化的 ops/snapshot 重新计算，服务重启后不回退。presence 的 `last_seen` 使用服务端观测时间，不信任客户端 `lastSeenMs`；后台每 30 秒清扫超时记录。

`DELETE /api/rooms/{doc}` 会先把房间数据写成 `archive/<doc>-<hash>.jsonl`，再删除 ops/presence/snapshot，并广播 `{"type":"room-deleted","doc":...}`。重复删除返回空计数，保证幂等。

## 测试

```bash
python -m unittest discover -s tests/server -v
```

当前 19 项服务端测试（含 v5.7 专项 11 项）。

## 安全提示

生产环境必须：

1. 配置 `PAPERSTUDIO_COLLAB_TOKENS` 或 token 文件，不要使用匿名开发模式。
2. 在服务端前部署 TLS 反向代理（Nginx/Caddy），对外只暴露 HTTPS/WSS。
3. 限制数据目录访问权限，定期备份 SQLite 文件。
4. 给外部 token 设置 `expiresAt`，并通过 `/api/metrics`、`/api/audit` 监控异常写入与配额。
