"""协作服务端 v5.7：SQLite 持久化封装。

在 v5.0 基础上增加：
- 快照乐观锁（baseSeq 必须等于当前 latestSeq，否则 StaleSnapshotError）；
- 快照压缩（保存快照后删除被覆盖的 ops，避免 ops 表无界增长）；
- presence TTL（读取时过滤过期记录，后台定时清扫）；
- 房间治理（统计、列表、归档删除）；
- 配额（单房间 ops 数、快照字节数）；
- 审计表（ops / snapshot / 房间删除）。

设计要点：
- 单个连接 + 线程锁，所有写操作都是短事务；seq 分配在 BEGIN IMMEDIATE 内完成，
  避免并发下重复分配。aiohttp 单事件循环直接同步调用即可，开销可忽略。
- 每个 doc（房间）独立维护 seq：新 seq = 该 doc 的 ops 最大 seq 与 snapshot seq 二者较大值 + 1。
  snapshot 也推进 seq，因此服务重启后 seq 不会回退。
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import sqlite3
import threading
import time
from pathlib import Path
from typing import Any

DB_FILENAME = "collab.sqlite3"

_ENV_MAX_OPS = "PAPERSTUDIO_MAX_OPS_PER_ROOM"
_ENV_MAX_SNAPSHOT = "PAPERSTUDIO_MAX_SNAPSHOT_BYTES"
_ENV_PRESENCE_TTL = "PAPERSTUDIO_PRESENCE_TTL_MS"

DEFAULT_MAX_OPS_PER_ROOM = 50000
DEFAULT_MAX_SNAPSHOT_BYTES = 8 * 1024 * 1024
DEFAULT_PRESENCE_TTL_MS = 90000


class StoreError(Exception):
    """存储层业务错误基类。"""


class StaleSnapshotError(StoreError):
    """快照的 baseSeq 与当前 latestSeq 不一致，说明客户端基线已过期。"""

    def __init__(self, latest_seq: int) -> None:
        super().__init__(f"stale snapshot baseSeq, latestSeq={latest_seq}")
        self.latest_seq = int(latest_seq)


class QuotaExceededError(StoreError):
    """房间配额超限。"""

    def __init__(self, message: str) -> None:
        super().__init__(message)


def _now_ms() -> int:
    return int(time.time() * 1000)


def _env_int(name: str, default: int) -> int:
    raw = os.environ.get(name, "")
    try:
        value = int(raw)
    except (TypeError, ValueError):
        return default
    return value if value > 0 else default


def _safe_name(doc_id: str) -> str:
    """把房间名转成可用的文件名片段，并附加短哈希避免碰撞。"""
    slug = re.sub(r"[^A-Za-z0-9._-]+", "_", doc_id).strip("._-") or "room"
    digest = hashlib.sha1(doc_id.encode("utf-8")).hexdigest()[:8]
    return f"{slug[:40]}-{digest}"


class Store:
    """线程安全的 sqlite 存储封装。"""

    def __init__(
        self,
        data_dir: str | Path,
        *,
        max_ops_per_room: int | None = None,
        max_snapshot_bytes: int | None = None,
        presence_ttl_ms: int | None = None,
    ) -> None:
        self.data_dir = Path(data_dir)
        self.data_dir.mkdir(parents=True, exist_ok=True)
        self.db_path = self.data_dir / DB_FILENAME
        self.max_ops_per_room = int(
            max_ops_per_room
            if max_ops_per_room is not None
            else _env_int(_ENV_MAX_OPS, DEFAULT_MAX_OPS_PER_ROOM)
        )
        self.max_snapshot_bytes = int(
            max_snapshot_bytes
            if max_snapshot_bytes is not None
            else _env_int(_ENV_MAX_SNAPSHOT, DEFAULT_MAX_SNAPSHOT_BYTES)
        )
        self.presence_ttl_ms = int(
            presence_ttl_ms
            if presence_ttl_ms is not None
            else _env_int(_ENV_PRESENCE_TTL, DEFAULT_PRESENCE_TTL_MS)
        )
        self._lock = threading.RLock()
        self._conn: sqlite3.Connection | None = None
        self.init_db()

    # ---------------------------------------------------------------- 基础
    def _connection(self) -> sqlite3.Connection:
        if self._conn is None:
            conn = sqlite3.connect(str(self.db_path), check_same_thread=False, timeout=10.0)
            conn.row_factory = sqlite3.Row
            conn.execute("PRAGMA journal_mode=WAL")
            conn.execute("PRAGMA busy_timeout=10000")
            self._conn = conn
        return self._conn

    def init_db(self) -> None:
        with self._lock:
            conn = self._connection()
            conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS rooms (
                    doc_id TEXT PRIMARY KEY,
                    created_at INTEGER NOT NULL
                );
                CREATE TABLE IF NOT EXISTS ops (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    doc_id TEXT NOT NULL,
                    seq INTEGER NOT NULL,
                    user_id TEXT NOT NULL,
                    payload TEXT NOT NULL,
                    created_at INTEGER NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_ops_doc_seq ON ops(doc_id, seq);
                CREATE TABLE IF NOT EXISTS snapshots (
                    doc_id TEXT PRIMARY KEY,
                    text TEXT NOT NULL,
                    seq INTEGER NOT NULL,
                    updated_at INTEGER NOT NULL
                );
                CREATE TABLE IF NOT EXISTS presence (
                    doc_id TEXT NOT NULL,
                    user_id TEXT NOT NULL,
                    payload TEXT NOT NULL,
                    last_seen INTEGER NOT NULL,
                    PRIMARY KEY (doc_id, user_id)
                );
                CREATE TABLE IF NOT EXISTS audit (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    doc_id TEXT NOT NULL,
                    user_id TEXT NOT NULL,
                    action TEXT NOT NULL,
                    seq INTEGER NOT NULL,
                    bytes INTEGER NOT NULL,
                    created_at INTEGER NOT NULL,
                    detail TEXT NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_audit_doc ON audit(doc_id, id);
                """
            )
            conn.commit()

    def close(self) -> None:
        with self._lock:
            if self._conn is not None:
                self._conn.close()
                self._conn = None

    def _ensure_room(self, conn: sqlite3.Connection, doc_id: str) -> None:
        conn.execute(
            "INSERT OR IGNORE INTO rooms(doc_id, created_at) VALUES (?, ?)",
            (doc_id, _now_ms()),
        )

    def _max_seq(self, conn: sqlite3.Connection, doc_id: str) -> int:
        row = conn.execute(
            """
            SELECT MAX(seq) AS m FROM (
                SELECT seq FROM ops WHERE doc_id = ?
                UNION ALL
                SELECT seq FROM snapshots WHERE doc_id = ?
            )
            """,
            (doc_id, doc_id),
        ).fetchone()
        return int(row["m"]) if row is not None and row["m"] is not None else 0

    def latest_seq(self, doc_id: str) -> int:
        with self._lock:
            return self._max_seq(self._connection(), doc_id)

    def _append_audit(
        self,
        conn: sqlite3.Connection,
        doc_id: str,
        user_id: str,
        action: str,
        seq: int,
        size: int,
        detail: dict[str, Any] | None = None,
    ) -> None:
        conn.execute(
            "INSERT INTO audit(doc_id, user_id, action, seq, bytes, created_at, detail) "
            "VALUES (?, ?, ?, ?, ?, ?, ?)",
            (
                doc_id,
                user_id,
                action,
                int(seq),
                int(size),
                _now_ms(),
                json.dumps(detail or {}, ensure_ascii=False),
            ),
        )

    # ---------------------------------------------------------------- ops
    def append_ops(self, doc_id: str, user_id: str, ops: list[Any]) -> list[int]:
        """持久化一批操作，为每个操作分配独立且递增的 seq，返回 seq 列表。"""
        if not isinstance(ops, list):
            raise ValueError("ops must be a list")
        seqs: list[int] = []
        with self._lock:
            conn = self._connection()
            conn.execute("BEGIN IMMEDIATE")
            try:
                self._ensure_room(conn, doc_id)
                count_row = conn.execute(
                    "SELECT COUNT(*) AS n FROM ops WHERE doc_id = ?", (doc_id,)
                ).fetchone()
                existing = int(count_row["n"]) if count_row is not None else 0
                if existing + len(ops) > self.max_ops_per_room:
                    raise QuotaExceededError(
                        f"room '{doc_id}' ops quota exceeded "
                        f"({existing + len(ops)} > {self.max_ops_per_room}); "
                        "save a snapshot to compact the operation log"
                    )
                seq = self._max_seq(conn, doc_id)
                now = _now_ms()
                total_bytes = 0
                for op in ops:
                    seq += 1
                    try:
                        payload = json.dumps(op, ensure_ascii=False)
                    except (TypeError, ValueError):
                        payload = json.dumps({"value": str(op)}, ensure_ascii=False)
                    total_bytes += len(payload.encode("utf-8"))
                    conn.execute(
                        "INSERT INTO ops(doc_id, seq, user_id, payload, created_at) "
                        "VALUES (?, ?, ?, ?, ?)",
                        (doc_id, seq, user_id, payload, now),
                    )
                    seqs.append(seq)
                if seqs:
                    self._append_audit(
                        conn,
                        doc_id,
                        user_id,
                        "ops",
                        seqs[-1],
                        total_bytes,
                        {"count": len(seqs), "firstSeq": seqs[0], "lastSeq": seqs[-1]},
                    )
                conn.commit()
            except Exception:
                conn.rollback()
                raise
        return seqs

    def get_ops_since(
        self, doc_id: str, since: int, limit: int | None = None
    ) -> tuple[list[dict[str, Any]], int, bool]:
        """返回 seq > since 的操作（附带 seq）、当前最新 seq、是否还有更多。

        limit 为 None 时返回全部（兼容旧客户端）；指定 limit 时多取一条用于判断 hasMore。
        """
        with self._lock:
            conn = self._connection()
            sql = "SELECT seq, payload FROM ops WHERE doc_id = ? AND seq > ? ORDER BY seq ASC"
            params: tuple[Any, ...] = (doc_id, since)
            has_more = False
            if limit is not None and limit > 0:
                rows = conn.execute(sql + " LIMIT ?", (*params, limit + 1)).fetchall()
                if len(rows) > limit:
                    has_more = True
                    rows = rows[:limit]
            else:
                rows = conn.execute(sql, params).fetchall()
            result: list[dict[str, Any]] = []
            for row in rows:
                try:
                    parsed = json.loads(row["payload"])
                except (TypeError, ValueError):
                    parsed = {"value": row["payload"]}
                if isinstance(parsed, dict):
                    op = dict(parsed)
                    op.setdefault("seq", int(row["seq"]))
                else:
                    op = {"value": parsed, "seq": int(row["seq"])}
                result.append(op)
            return result, self._max_seq(conn, doc_id), has_more

    # ---------------------------------------------------------------- snapshot
    def save_snapshot(self, doc_id: str, user_id: str, text: str, base_seq: int) -> int:
        """保存快照并推进 seq，返回快照对应的新 seq。

        乐观锁：base_seq 必须等于当前 latestSeq；否则抛 StaleSnapshotError，
        调用方应返回 409 并让客户端先拉增量。成功后在同一事务内删除 seq <= base_seq
        的 ops（这些操作已包含在快照文本里），从而压缩 ops 表。
        """
        if not isinstance(text, str):
            raise ValueError("text must be a string")
        size = len(text.encode("utf-8"))
        if size > self.max_snapshot_bytes:
            raise QuotaExceededError(
                f"snapshot too large ({size} > {self.max_snapshot_bytes} bytes)"
            )
        with self._lock:
            conn = self._connection()
            conn.execute("BEGIN IMMEDIATE")
            try:
                self._ensure_room(conn, doc_id)
                latest = self._max_seq(conn, doc_id)
                if int(base_seq) != latest:
                    raise StaleSnapshotError(latest)
                seq = latest + 1
                conn.execute(
                    "INSERT INTO snapshots(doc_id, text, seq, updated_at) VALUES (?, ?, ?, ?) "
                    "ON CONFLICT(doc_id) DO UPDATE SET "
                    "text=excluded.text, seq=excluded.seq, updated_at=excluded.updated_at",
                    (doc_id, text, seq, _now_ms()),
                )
                deleted = conn.execute(
                    "DELETE FROM ops WHERE doc_id = ? AND seq <= ?", (doc_id, int(base_seq))
                ).rowcount
                self._append_audit(
                    conn,
                    doc_id,
                    user_id,
                    "snapshot",
                    seq,
                    size,
                    {"baseSeq": int(base_seq), "compactedOps": int(deleted)},
                )
                conn.commit()
            except Exception:
                conn.rollback()
                raise
        return seq

    def get_snapshot(self, doc_id: str) -> dict[str, Any] | None:
        with self._lock:
            row = self._connection().execute(
                "SELECT text, seq FROM snapshots WHERE doc_id = ?", (doc_id,)
            ).fetchone()
        if row is None:
            return None
        return {"text": row["text"], "seq": int(row["seq"])}

    # ---------------------------------------------------------------- presence
    def upsert_presence(self, doc_id: str, user_id: str, payload: dict[str, Any]) -> None:
        """写入/更新某个用户在某房间的 presence（按 doc_id + user_id 覆盖）。"""
        body = dict(payload)
        client_seen = body.get("lastSeenMs")
        observed = _now_ms()
        if not isinstance(client_seen, (int, float)):
            client_seen = observed
        body["userId"] = user_id
        body["lastSeenMs"] = int(client_seen)
        try:
            encoded = json.dumps(body, ensure_ascii=False)
        except (TypeError, ValueError):
            encoded = json.dumps({"userId": user_id, "lastSeenMs": int(client_seen)})
        with self._lock:
            conn = self._connection()
            conn.execute("BEGIN IMMEDIATE")
            try:
                self._ensure_room(conn, doc_id)
                conn.execute(
                    "INSERT INTO presence(doc_id, user_id, payload, last_seen) VALUES (?, ?, ?, ?) "
                    "ON CONFLICT(doc_id, user_id) DO UPDATE SET "
                    "payload=excluded.payload, last_seen=excluded.last_seen",
                    (doc_id, user_id, encoded, int(observed)),
                )
                conn.commit()
            except Exception:
                conn.rollback()
                raise

    def list_presence(
        self, doc_id: str, *, include_stale: bool = False, ttl_ms: int | None = None
    ) -> list[dict[str, Any]]:
        """返回房间内的 presence。

        默认只返回 last_seen 在 TTL 内的活跃记录；include_stale=True 返回全部（仅 admin 接口使用）。
        """
        ttl = int(ttl_ms if ttl_ms is not None else self.presence_ttl_ms)
        cutoff = _now_ms() - ttl
        sql = "SELECT user_id, payload FROM presence WHERE doc_id = ?"
        params: tuple[Any, ...] = (doc_id,)
        if not include_stale:
            sql += " AND last_seen >= ?"
            params = (doc_id, cutoff)
        sql += " ORDER BY user_id ASC"
        with self._lock:
            rows = self._connection().execute(sql, params).fetchall()
        result: list[dict[str, Any]] = []
        for row in rows:
            try:
                parsed = json.loads(row["payload"])
            except (TypeError, ValueError):
                parsed = {}
            if not isinstance(parsed, dict):
                parsed = {}
            parsed.setdefault("userId", row["user_id"])
            result.append(parsed)
        return result

    def sweep_presence(self, ttl_ms: int | None = None) -> int:
        """删除 last_seen 超过 TTL 的 presence，返回删除行数。"""
        ttl = int(ttl_ms if ttl_ms is not None else self.presence_ttl_ms)
        cutoff = _now_ms() - ttl
        with self._lock:
            conn = self._connection()
            row = conn.execute("DELETE FROM presence WHERE last_seen < ?", (cutoff,))
            conn.commit()
            return int(row.rowcount or 0)

    def delete_presence(self, doc_id: str, user_id: str) -> None:
        with self._lock:
            conn = self._connection()
            conn.execute(
                "DELETE FROM presence WHERE doc_id = ? AND user_id = ?", (doc_id, user_id)
            )
            conn.commit()

    # ---------------------------------------------------------------- 房间治理
    def room_stats(self, doc_id: str) -> dict[str, Any] | None:
        """返回单个房间的统计信息；房间不存在时返回 None。"""
        with self._lock:
            conn = self._connection()
            exists = conn.execute("SELECT 1 FROM rooms WHERE doc_id = ?", (doc_id,)).fetchone()
            if exists is None:
                return None
            ops_count = conn.execute(
                "SELECT COUNT(*) AS n FROM ops WHERE doc_id = ?", (doc_id,)
            ).fetchone()["n"]
            ops_bytes = conn.execute(
                "SELECT COALESCE(SUM(LENGTH(payload)), 0) AS n FROM ops WHERE doc_id = ?",
                (doc_id,),
            ).fetchone()["n"]
            snap = conn.execute(
                "SELECT seq, LENGTH(text) AS n, updated_at FROM snapshots WHERE doc_id = ?",
                (doc_id,),
            ).fetchone()
            presence_count = conn.execute(
                "SELECT COUNT(*) AS n FROM presence WHERE doc_id = ? AND last_seen >= ?",
                (doc_id, _now_ms() - self.presence_ttl_ms),
            ).fetchone()["n"]
            last_activity = conn.execute(
                """
                SELECT MAX(ts) AS m FROM (
                    SELECT MAX(created_at) AS ts FROM ops WHERE doc_id = ?
                    UNION ALL
                    SELECT updated_at AS ts FROM snapshots WHERE doc_id = ?
                    UNION ALL
                    SELECT MAX(last_seen) AS ts FROM presence WHERE doc_id = ?
                )
                """,
                (doc_id, doc_id, doc_id),
            ).fetchone()["m"]
            created_at = conn.execute(
                "SELECT created_at FROM rooms WHERE doc_id = ?", (doc_id,)
            ).fetchone()["created_at"]
        return {
            "doc": doc_id,
            "createdAt": int(created_at),
            "lastActivityMs": int(last_activity or 0),
            "ops": int(ops_count),
            "opsBytes": int(ops_bytes),
            "snapshotSeq": int(snap["seq"]) if snap is not None else 0,
            "snapshotBytes": int(snap["n"]) if snap is not None else 0,
            "presence": int(presence_count),
            "latestSeq": int(self._max_seq(conn, doc_id)),
        }

    def list_rooms(self) -> list[dict[str, Any]]:
        with self._lock:
            rows = self._connection().execute(
                "SELECT doc_id FROM rooms ORDER BY doc_id ASC"
            ).fetchall()
            doc_ids = [row["doc_id"] for row in rows]
        stats: list[dict[str, Any]] = []
        for doc_id in doc_ids:
            item = self.room_stats(doc_id)
            if item is not None:
                item["latestSeq"] = self.latest_seq(doc_id)
                stats.append(item)
        return stats

    def database_size_bytes(self) -> int:
        total = 0
        for path in (self.db_path, self.db_path.with_name(self.db_path.name + "-wal"),
                     self.db_path.with_name(self.db_path.name + "-shm")):
            try:
                total += path.stat().st_size
            except OSError:
                continue
        return total

    def archive_room(self, doc_id: str, archive_dir: str | Path) -> tuple[Path, int, int]:
        """把房间的快照与 ops 写成 JSONL 归档，返回 (路径, ops 数, 快照字节)。"""
        directory = Path(archive_dir)
        directory.mkdir(parents=True, exist_ok=True)
        path = directory / f"{_safe_name(doc_id)}-{int(time.time() * 1000)}.jsonl"
        with self._lock:
            conn = self._connection()
            snap = conn.execute(
                "SELECT text, seq, updated_at FROM snapshots WHERE doc_id = ?", (doc_id,)
            ).fetchone()
            rows = conn.execute(
                "SELECT seq, user_id, payload, created_at FROM ops WHERE doc_id = ? "
                "ORDER BY seq ASC",
                (doc_id,),
            ).fetchall()
        snapshot_seq = int(snap["seq"]) if snap is not None else 0
        snapshot_bytes = len(snap["text"].encode("utf-8")) if snap is not None else 0
        with path.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write(
                json.dumps(
                    {
                        "type": "room",
                        "doc": doc_id,
                        "archivedAtMs": _now_ms(),
                        "snapshotSeq": snapshot_seq,
                        "ops": len(rows),
                    },
                    ensure_ascii=False,
                )
                + "\n"
            )
            if snap is not None:
                handle.write(
                    json.dumps(
                        {
                            "type": "snapshot",
                            "seq": snapshot_seq,
                            "updatedAt": int(snap["updated_at"]),
                            "text": snap["text"],
                        },
                        ensure_ascii=False,
                    )
                    + "\n"
                )
            for row in rows:
                try:
                    op = json.loads(row["payload"])
                except (TypeError, ValueError):
                    op = {"value": row["payload"]}
                handle.write(
                    json.dumps(
                        {
                            "type": "op",
                            "seq": int(row["seq"]),
                            "user": row["user_id"],
                            "createdAt": int(row["created_at"]),
                            "op": op,
                        },
                        ensure_ascii=False,
                    )
                    + "\n"
                )
        return path, len(rows), snapshot_bytes

    def delete_room(self, doc_id: str, *, archive_path: str | None = None) -> dict[str, int]:
        """删除房间的全部数据（审计表保留），返回删除行数。"""
        with self._lock:
            conn = self._connection()
            conn.execute("BEGIN IMMEDIATE")
            try:
                latest_before = self._max_seq(conn, doc_id)
                counts = {
                    "ops": int(
                        conn.execute("DELETE FROM ops WHERE doc_id = ?", (doc_id,)).rowcount or 0
                    ),
                    "snapshots": int(
                        conn.execute(
                            "DELETE FROM snapshots WHERE doc_id = ?", (doc_id,)
                        ).rowcount
                        or 0
                    ),
                    "presence": int(
                        conn.execute(
                            "DELETE FROM presence WHERE doc_id = ?", (doc_id,)
                        ).rowcount
                        or 0
                    ),
                    "rooms": int(
                        conn.execute("DELETE FROM rooms WHERE doc_id = ?", (doc_id,)).rowcount or 0
                    ),
                }
                self._append_audit(
                    conn,
                    doc_id,
                    "admin",
                    "room-delete",
                    latest_before,
                    0,
                    {"archive": archive_path or "", "counts": counts},
                )
                conn.commit()
            except Exception:
                conn.rollback()
                raise
        return counts

    # ---------------------------------------------------------------- 审计
    def record_audit(
        self,
        doc_id: str,
        user_id: str,
        action: str,
        seq: int = 0,
        size: int = 0,
        detail: dict[str, Any] | None = None,
    ) -> None:
        with self._lock:
            conn = self._connection()
            self._append_audit(conn, doc_id, user_id, action, seq, size, detail)
            conn.commit()

    def list_audit(self, doc_id: str | None = None, limit: int = 100) -> list[dict[str, Any]]:
        limit = max(1, min(int(limit), 1000))
        sql = "SELECT * FROM audit"
        params: tuple[Any, ...] = ()
        if doc_id:
            sql += " WHERE doc_id = ?"
            params = (doc_id,)
        sql += " ORDER BY id DESC LIMIT ?"
        params = (*params, limit)
        with self._lock:
            rows = self._connection().execute(sql, params).fetchall()
        result: list[dict[str, Any]] = []
        for row in rows:
            try:
                detail = json.loads(row["detail"])
            except (TypeError, ValueError):
                detail = {}
            result.append(
                {
                    "id": int(row["id"]),
                    "doc": row["doc_id"],
                    "userId": row["user_id"],
                    "action": row["action"],
                    "seq": int(row["seq"]),
                    "bytes": int(row["bytes"]),
                    "createdAt": int(row["created_at"]),
                    "detail": detail,
                }
            )
        return result