"""协作服务端 v5.7（aiohttp）。

在 v5.0 的 HTTP + WebSocket 协作协议上增加：
- 快照乐观锁与 ops 压缩（POST /api/snapshot、WS snapshot）；
- presence TTL 过滤与后台清扫；
- 房间统计 / 归档删除（/api/rooms）；
- 指标与审计（/api/metrics、/api/audit）；
- token 文件热加载、过期校验与失败限流。

启动：
    python -m server.app --host 0.0.0.0 --port 8787 --data-dir ./collab-data
    python server/app.py --init-db
"""

from __future__ import annotations

import argparse
import asyncio
import json
import logging
import os
import time
from collections import defaultdict
from dataclasses import dataclass
from typing import Any

from aiohttp import WSMsgType, web

try:  # python -m server.app
    from .auth import AuthManager, token_from_request
    from .store import QuotaExceededError, StaleSnapshotError, Store
except ImportError:  # python server/app.py
    from auth import AuthManager, token_from_request
    from store import QuotaExceededError, StaleSnapshotError, Store

logger = logging.getLogger("paperstudio.collab")

VERSION = "5.7.0"
DEFAULT_HOST = "0.0.0.0"
DEFAULT_PORT = 8787
DEFAULT_DATA_DIR = "./collab-data"
DEFAULT_DOC = "default"
DEFAULT_WS_OPS_LIMIT = 2000
MAX_OPS_PAGE = 10000
PRESENCE_FIELDS = (
    "userId",
    "displayName",
    "color",
    "filePath",
    "cursorPos",
    "anchorPos",
    "lastSeenMs",
)


def _now_ms() -> int:
    return int(time.time() * 1000)


def _to_int(value: Any, fallback: int = 0) -> int:
    if value is None or value == "":
        return fallback
    try:
        return int(value)
    except (TypeError, ValueError):
        try:
            return int(float(value))
        except (TypeError, ValueError):
            return fallback


def _truthy(value: Any) -> bool:
    return str(value or "").strip().lower() in ("1", "true", "yes", "on")


@dataclass(eq=False)
class Connection:
    """一个 WebSocket 连接的会话信息。"""

    ws: web.WebSocketResponse
    user_id: str
    can_write: bool
    is_admin: bool = False


STORE_KEY: web.AppKey[Store] = web.AppKey("store")
AUTH_KEY: web.AppKey[AuthManager] = web.AppKey("auth")
ROOMS_KEY: web.AppKey[dict[str, set[Connection]]] = web.AppKey("rooms")
START_KEY: web.AppKey[float] = web.AppKey("started_at")
SWEEP_INTERVAL_KEY: web.AppKey[float] = web.AppKey("sweep_interval")
SWEEP_TASK_KEY: web.AppKey[asyncio.Task[None] | None] = web.AppKey("sweep_task")


def _client_key(request: web.Request) -> str:
    return request.remote or "unknown"


def _check(
    request: web.Request, room: str, *, write: bool = False
) -> tuple[bool, int, str, Any]:
    """统一鉴权 + 失败限流：返回 (是否允许, 状态码, 错误文本, Principal)。"""
    source = _client_key(request)
    auth: AuthManager = request.app[AUTH_KEY]
    limited = not auth.allow_attempt(source)
    token = token_from_request(request.headers, request.query)
    ok, status, error = auth.authorize(token, room, write=write)
    if not ok:
        if status == 401:
            auth.record_failure(source)
        # 超过阈值的来源只拦截失败请求；合法 token 仍可正常通过，避免永久锁死。
        if limited:
            return False, 429, "too many failed authentication attempts", None
        return False, status, error, None
    auth.record_success(source)
    return True, status, error, auth.resolve(token)


def _auth_failed(status: int, error: str) -> web.Response:
    return web.json_response({"error": error}, status=status)


def _require_admin(principal: Any) -> bool:
    return bool(principal) and bool(getattr(principal, "is_admin", False))


async def _load_json(request: web.Request) -> dict[str, Any]:
    try:
        data = await request.json()
    except Exception as exc:  # aiohttp 的 JSONDecodeError / ContentTypeError 等
        raise ValueError("invalid JSON body") from exc
    if not isinstance(data, dict):
        raise ValueError("JSON body must be an object")
    return data


async def _broadcast(
    room: set[Connection], message: dict[str, Any], *, exclude: Connection | None = None
) -> None:
    """向房间内连接广播消息；发送失败的连接由其自身循环负责清理。"""
    for conn in list(room):
        if conn is exclude:
            continue
        try:
            await conn.ws.send_json(message)
        except Exception:  # pragma: no cover - 网络断开属正常情况
            logger.debug("WebSocket 广播失败，忽略: %s", conn.user_id)


routes = web.RouteTableDef()


@routes.get("/api/health")
async def health(request: web.Request) -> web.Response:
    """健康检查（无需认证）。"""
    store: Store = request.app[STORE_KEY]
    return web.json_response(
        {
            "status": "ok",
            "version": VERSION,
            "service": "paperstudio-collab",
            "time_ms": _now_ms(),
            "presenceTtlMs": store.presence_ttl_ms,
            "limits": {
                "maxOpsPerRoom": store.max_ops_per_room,
                "maxSnapshotBytes": store.max_snapshot_bytes,
            },
        }
    )


@routes.post("/api/presence")
async def post_presence(request: web.Request) -> web.Response:
    """发布 presence。v4 客户端不传 doc，此时退化为按 userId 作为房间名。"""
    try:
        body = await _load_json(request)
    except ValueError as exc:
        return _auth_failed(400, str(exc))
    doc = str(body.get("doc") or body.get("userId") or DEFAULT_DOC)
    ok, status, error, _ = _check(request, doc)
    if not ok:
        return _auth_failed(status, error)

    payload = {key: body[key] for key in PRESENCE_FIELDS if key in body}
    user_id = str(payload.get("userId") or "anonymous")
    payload["userId"] = user_id
    store: Store = request.app[STORE_KEY]
    store.upsert_presence(doc, user_id, payload)
    return web.json_response({"status": "ok"})


@routes.get("/api/presence")
async def get_presence(request: web.Request) -> web.Response:
    """查询房间内的 presence 列表（默认只返回 TTL 内的活跃记录）。"""
    doc = request.query.get("doc") or DEFAULT_DOC
    ok, status, error, principal = _check(request, doc)
    if not ok:
        return _auth_failed(status, error)
    include_stale = _truthy(request.query.get("includeStale"))
    if include_stale and not _require_admin(principal):
        return _auth_failed(403, "includeStale requires an admin token")
    store: Store = request.app[STORE_KEY]
    return web.json_response(store.list_presence(doc, include_stale=include_stale))


@routes.post("/api/ops")
async def post_ops(request: web.Request) -> web.Response:
    """提交操作批次，返回分配到的 seq 与房间最新 seq。"""
    try:
        body = await _load_json(request)
    except ValueError as exc:
        return _auth_failed(400, str(exc))
    doc = str(body.get("doc") or DEFAULT_DOC)
    ok, status, error, _ = _check(request, doc, write=True)
    if not ok:
        return _auth_failed(status, error)
    ops = body.get("ops")
    if not isinstance(ops, list):
        return _auth_failed(400, "ops must be a list")

    user_id = str(body.get("userId") or "anonymous")
    store: Store = request.app[STORE_KEY]
    try:
        seqs = store.append_ops(doc, user_id, ops)
    except QuotaExceededError as exc:
        return web.json_response({"error": str(exc)}, status=413)
    latest = store.latest_seq(doc)
    return web.json_response({"seq": seqs[-1] if seqs else latest, "latestSeq": latest})


@routes.get("/api/ops")
async def get_ops(request: web.Request) -> web.Response:
    """拉取 seq > since 的操作增量；可选 limit 分页。"""
    doc = request.query.get("doc") or DEFAULT_DOC
    ok, status, error, _ = _check(request, doc)
    if not ok:
        return _auth_failed(status, error)
    since = _to_int(request.query.get("since"), 0)
    limit_raw = request.query.get("limit")
    limit = None
    if limit_raw:
        limit = max(1, min(_to_int(limit_raw, 0), MAX_OPS_PAGE))
    store: Store = request.app[STORE_KEY]
    ops, latest, has_more = store.get_ops_since(doc, since, limit=limit)
    return web.json_response({"ops": ops, "latestSeq": latest, "hasMore": has_more})


@routes.post("/api/snapshot")
async def post_snapshot(request: web.Request) -> web.Response:
    """保存快照；baseSeq 必须等于服务端 latestSeq（乐观锁），成功后压缩 ops。"""
    try:
        body = await _load_json(request)
    except ValueError as exc:
        return _auth_failed(400, str(exc))
    doc = str(body.get("doc") or DEFAULT_DOC)
    ok, status, error, _ = _check(request, doc, write=True)
    if not ok:
        return _auth_failed(status, error)
    text = body.get("text")
    if not isinstance(text, str):
        return _auth_failed(400, "text must be a string")

    user_id = str(body.get("userId") or "anonymous")
    store: Store = request.app[STORE_KEY]
    try:
        seq = store.save_snapshot(doc, user_id, text, _to_int(body.get("baseSeq"), 0))
    except StaleSnapshotError as exc:
        return web.json_response(
            {"error": "stale baseSeq", "latestSeq": exc.latest_seq}, status=409
        )
    except QuotaExceededError as exc:
        return web.json_response({"error": str(exc)}, status=413)

    rooms: dict[str, set[Connection]] = request.app[ROOMS_KEY]
    # 快照广播必须带 text：其他客户端需要用它重置本地 CRDT 基线，
    # 否则服务端压缩掉的 ops 会让客户端状态永久分叉。
    await _broadcast(
        rooms.get(doc, set()),
        {"type": "snapshot", "seq": seq, "from": user_id, "text": text},
    )
    return web.json_response({"status": "ok", "seq": seq})


@routes.get("/api/snapshot")
async def get_snapshot(request: web.Request) -> web.Response:
    """读取房间快照；不存在时返回空文本与 seq=0。"""
    doc = request.query.get("doc") or DEFAULT_DOC
    ok, status, error, _ = _check(request, doc)
    if not ok:
        return _auth_failed(status, error)
    store: Store = request.app[STORE_KEY]
    snapshot = store.get_snapshot(doc) or {"text": "", "seq": 0}
    return web.json_response(snapshot)


@routes.get("/api/rooms")
async def get_rooms(request: web.Request) -> web.Response:
    """管理员：列出所有房间统计。"""
    ok, status, error, principal = _check(request, "*")
    if not ok:
        return _auth_failed(status, error)
    if not _require_admin(principal):
        return _auth_failed(403, "admin token required")
    store: Store = request.app[STORE_KEY]
    return web.json_response({"rooms": store.list_rooms()})


@routes.delete("/api/rooms/{doc}")
async def delete_room(request: web.Request) -> web.Response:
    """管理员：归档并删除房间；幂等，重复删除返回零计数。"""
    doc = request.match_info.get("doc") or request.query.get("doc") or DEFAULT_DOC
    ok, status, error, principal = _check(request, "*")
    if not ok:
        return _auth_failed(status, error)
    if not _require_admin(principal):
        return _auth_failed(403, "admin token required")
    store: Store = request.app[STORE_KEY]
    if store.room_stats(doc) is None:
        return web.json_response({"status": "ok", "deleted": {}})
    archive_dir = store.data_dir / "archive"
    path, _ops, _bytes = store.archive_room(doc, archive_dir)
    counts = store.delete_room(doc, archive_path=str(path))
    rooms: dict[str, set[Connection]] = request.app[ROOMS_KEY]
    await _broadcast(rooms.get(doc, set()), {"type": "room-deleted", "doc": doc})
    return web.json_response(
        {"status": "ok", "archive": str(path), "deleted": counts}
    )


@routes.get("/api/metrics")
async def get_metrics(request: web.Request) -> web.Response:
    """管理员：运行指标（房间、ops、presence、连接数、库大小）。"""
    ok, status, error, principal = _check(request, "*")
    if not ok:
        return _auth_failed(status, error)
    if not _require_admin(principal):
        return _auth_failed(403, "admin token required")
    store: Store = request.app[STORE_KEY]
    rooms_data = store.list_rooms()
    rooms_map: dict[str, set[Connection]] = request.app[ROOMS_KEY]
    return web.json_response(
        {
            "version": VERSION,
            "uptimeSec": int(time.time() - request.app[START_KEY]),
            "rooms": len(rooms_data),
            "totalOps": sum(int(item.get("ops", 0)) for item in rooms_data),
            "totalPresence": sum(int(item.get("presence", 0)) for item in rooms_data),
            "connections": sum(len(conns) for conns in rooms_map.values()),
            "dbBytes": store.database_size_bytes(),
            "presenceTtlMs": store.presence_ttl_ms,
        }
    )


@routes.get("/api/audit")
async def get_audit(request: web.Request) -> web.Response:
    """管理员：读取审计日志（可按 doc 过滤）。"""
    ok, status, error, principal = _check(request, "*")
    if not ok:
        return _auth_failed(status, error)
    if not _require_admin(principal):
        return _auth_failed(403, "admin token required")
    doc = request.query.get("doc") or None
    limit = max(1, min(_to_int(request.query.get("limit"), 100), 1000))
    store: Store = request.app[STORE_KEY]
    return web.json_response({"events": store.list_audit(doc, limit)})


@routes.get("/ws")
async def websocket(request: web.Request) -> web.WebSocketResponse:
    """WebSocket 实时协作端点：/ws?doc=<docId>&userId=<uid>&since=<seq>&token=<token>。"""
    doc = request.query.get("doc") or DEFAULT_DOC
    user_id = request.query.get("userId") or "anonymous"
    since = max(0, _to_int(request.query.get("since"), 0))
    ok, status, error, principal = _check(request, doc)
    if not ok:
        return _auth_failed(status, error)  # type: ignore[return-value]

    ws = web.WebSocketResponse(heartbeat=20.0, autoping=True, max_msg_size=4 * 1024 * 1024)
    await ws.prepare(request)

    rooms: dict[str, set[Connection]] = request.app[ROOMS_KEY]
    room = rooms.setdefault(doc, set())
    conn = Connection(
        ws=ws,
        user_id=user_id,
        can_write=bool(principal and principal.can_write),
        is_admin=bool(principal and getattr(principal, "is_admin", False)),
    )
    room.add(conn)
    store: Store = request.app[STORE_KEY]

    try:
        snapshot = store.get_snapshot(doc) or {"text": "", "seq": 0}
        # 快照已经覆盖的 ops 不再重放；客户端断线重连时按 since 补增量。
        effective_since = max(since, int(snapshot.get("seq", 0)))
        ops, latest, has_more = store.get_ops_since(
            doc, effective_since, limit=DEFAULT_WS_OPS_LIMIT
        )
        await ws.send_json(
            {
                "type": "hello",
                "seq": latest,
                "presence": store.list_presence(doc),
                "snapshot": snapshot,
                "ops": ops,
                "hasMore": has_more,
                "presenceTtlMs": store.presence_ttl_ms,
            }
        )
        async for msg in ws:
            if msg.type == WSMsgType.TEXT:
                try:
                    data = json.loads(msg.data)
                except (TypeError, ValueError):
                    await ws.send_json({"type": "error", "error": "invalid JSON"})
                    continue
                if not isinstance(data, dict):
                    continue
                mtype = str(data.get("type", "")).lower()

                if mtype == "hello":
                    since_req = max(0, _to_int(data.get("since"), 0))
                    limit = max(
                        1,
                        min(
                            _to_int(data.get("limit"), DEFAULT_WS_OPS_LIMIT),
                            DEFAULT_WS_OPS_LIMIT,
                        ),
                    )
                    ops, latest, has_more = store.get_ops_since(
                        doc, since_req, limit=limit
                    )
                    await ws.send_json(
                        {"type": "ops", "ops": ops, "seq": latest, "hasMore": has_more}
                    )

                elif mtype == "ops":
                    if not conn.can_write:
                        await ws.send_json({"type": "error", "error": "read-only token"})
                        continue
                    ops = data.get("ops")
                    if not isinstance(ops, list):
                        await ws.send_json({"type": "error", "error": "ops must be a list"})
                        continue
                    try:
                        seqs = store.append_ops(doc, user_id, ops)
                    except QuotaExceededError as exc:
                        await ws.send_json({"type": "error", "error": str(exc), "code": "quota"})
                        continue
                    annotated: list[dict[str, Any]] = []
                    for op, seq in zip(ops, seqs):
                        if isinstance(op, dict):
                            item = dict(op)
                            item.setdefault("seq", seq)
                        else:
                            item = {"value": op, "seq": seq}
                        annotated.append(item)
                    batch_seq = seqs[-1] if seqs else store.latest_seq(doc)
                    await _broadcast(
                        room,
                        {"type": "ops", "ops": annotated, "seq": batch_seq, "from": user_id},
                        exclude=conn,
                    )
                    if _truthy(data.get("ack")):
                        await ws.send_json({"type": "ack", "seq": batch_seq})

                elif mtype == "snapshot":
                    if not conn.can_write:
                        await ws.send_json({"type": "error", "error": "read-only token"})
                        continue
                    text = data.get("text")
                    if not isinstance(text, str):
                        await ws.send_json({"type": "error", "error": "text must be a string"})
                        continue
                    base_seq = _to_int(data.get("baseSeq"), -1)
                    if base_seq < 0:
                        await ws.send_json({"type": "error", "error": "baseSeq is required"})
                        continue
                    try:
                        seq = store.save_snapshot(doc, user_id, text, base_seq)
                    except StaleSnapshotError as exc:
                        await ws.send_json(
                            {
                                "type": "error",
                                "error": "stale baseSeq",
                                "code": "stale_snapshot",
                                "latestSeq": exc.latest_seq,
                            }
                        )
                        continue
                    except QuotaExceededError as exc:
                        await ws.send_json(
                            {"type": "error", "error": str(exc), "code": "quota"}
                        )
                        continue
                    await ws.send_json({"type": "snapshot", "seq": seq, "from": user_id})
                    # 上传者本地已是该快照内容，只通知基线；其他人收到 text 后重置基线。
                    await _broadcast(
                        room,
                        {"type": "snapshot", "seq": seq, "from": user_id, "text": text},
                        exclude=conn,
                    )

                elif mtype == "presence":
                    payload = {key: data[key] for key in PRESENCE_FIELDS if key in data}
                    payload["userId"] = user_id
                    store.upsert_presence(doc, user_id, payload)
                    await _broadcast(
                        room, {"type": "presence", "presence": store.list_presence(doc)}
                    )

                elif mtype == "leave":
                    store.delete_presence(doc, user_id)
                    await _broadcast(
                        room, {"type": "presence", "presence": store.list_presence(doc)}
                    )

                else:
                    await ws.send_json(
                        {"type": "error", "error": f"unknown message type '{mtype}'"}
                    )

            elif msg.type in (WSMsgType.CLOSE, WSMsgType.CLOSING, WSMsgType.CLOSED):
                break
            elif msg.type == WSMsgType.ERROR:
                break
    finally:
        room.discard(conn)
        # 同一用户可能开多个连接：仅在最后一个连接断开时清理 presence
        if not any(c.user_id == user_id for c in room):
            store.delete_presence(doc, user_id)
            await _broadcast(room, {"type": "presence", "presence": store.list_presence(doc)})
        if not room and rooms.get(doc) is room:
            del rooms[doc]
    return ws


async def _presence_sweeper(app: web.Application) -> None:
    interval = float(app[SWEEP_INTERVAL_KEY])
    try:
        while True:
            await asyncio.sleep(interval)
            store: Store = app[STORE_KEY]
            removed = store.sweep_presence()
            if removed:
                logger.info("presence 清扫：删除 %d 条过期记录", removed)
    except asyncio.CancelledError:  # pragma: no cover - 正常关闭
        raise


def create_app(
    data_dir: str | None = None,
    *,
    tokens_env: str | None = None,
    tokens_file: str | None = None,
    presence_ttl_ms: int | None = None,
    max_ops_per_room: int | None = None,
    max_snapshot_bytes: int | None = None,
    sweep_interval_s: float = 30.0,
    auth_max_failures: int | None = None,
    auth_failure_window_s: float | None = None,
) -> web.Application:
    """构造 aiohttp 应用。tokens_env 显式传空串可强制进入匿名模式。"""
    store = Store(
        data_dir or os.environ.get("PAPERSTUDIO_COLLAB_DATA", DEFAULT_DATA_DIR),
        max_ops_per_room=max_ops_per_room,
        max_snapshot_bytes=max_snapshot_bytes,
        presence_ttl_ms=presence_ttl_ms,
    )
    app = web.Application(client_max_size=max(store.max_snapshot_bytes + 2 * 1024 * 1024,
                                              16 * 1024 * 1024))
    app[STORE_KEY] = store
    app[AUTH_KEY] = AuthManager(
        tokens_env,
        tokens_file=tokens_file,
        max_failures=auth_max_failures,
        failure_window_s=auth_failure_window_s,
    )
    app[ROOMS_KEY] = defaultdict(set)
    app[START_KEY] = time.time()
    app[SWEEP_INTERVAL_KEY] = max(1.0, float(sweep_interval_s))
    app[SWEEP_TASK_KEY] = None
    app.add_routes(routes)

    async def on_startup(_app: web.Application) -> None:
        _app[SWEEP_TASK_KEY] = asyncio.create_task(_presence_sweeper(_app))

    async def on_cleanup(_app: web.Application) -> None:
        task = _app[SWEEP_TASK_KEY]
        if task is not None:
            task.cancel()
            try:
                await task
            except asyncio.CancelledError:
                pass
        store.close()

    app.on_startup.append(on_startup)
    app.on_cleanup.append(on_cleanup)
    logger.info("协作服务已初始化，数据目录: %s", store.data_dir)
    return app


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="PaperStudio v5.7 协作服务端")
    parser.add_argument("--host", default=DEFAULT_HOST, help="监听地址（默认 0.0.0.0）")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help="监听端口（默认 8787）")
    parser.add_argument(
        "--data-dir",
        default=os.environ.get("PAPERSTUDIO_COLLAB_DATA", DEFAULT_DATA_DIR),
        help="SQLite 数据目录（默认 ./collab-data）",
    )
    parser.add_argument("--tokens-file", default=None, help="JSON token 配置文件")
    parser.add_argument("--presence-ttl", type=int, default=None, help="presence TTL（毫秒）")
    parser.add_argument("--init-db", action="store_true", help="仅初始化数据库后退出")
    args = parser.parse_args(argv)

    logging.basicConfig(
        level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s"
    )

    if args.init_db:
        store = Store(
            args.data_dir,
            presence_ttl_ms=args.presence_ttl,
        )
        logger.info("数据库已初始化: %s", store.db_path)
        store.close()
        return 0

    web.run_app(
        create_app(
            args.data_dir,
            tokens_file=args.tokens_file,
            presence_ttl_ms=args.presence_ttl,
        ),
        host=args.host,
        port=args.port,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())