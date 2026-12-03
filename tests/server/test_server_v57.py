"""v5.7 协作服务端专项测试：快照 CAS/压缩、presence TTL、房间治理、指标、审计、
token 热加载与失败限流、配额。

运行：python -m unittest discover -s tests/server -v
"""

from __future__ import annotations

import asyncio
import json
import os
import tempfile
import time
import unittest
from pathlib import Path

from aiohttp.test_utils import TestClient, TestServer

from server.app import STORE_KEY, create_app
from server.store import Store


def make_op(text: str = "a", counter: int = 1) -> dict:
    return {
        "kind": "insert",
        "id": f"site-1:{counter}",
        "site": "site-1",
        "counter": counter,
        "parent": "seed:0",
        "parentSite": "seed",
        "parentCounter": 0,
        "text": text,
        "siteCounter": counter,
    }


ADMIN_ENV = "root:admin:*;ro:readonly:*;rw:readwrite:*"


class ServerV57TestCase(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self) -> None:
        self.tmpdir = tempfile.TemporaryDirectory()
        self.data_dir = os.path.join(self.tmpdir.name, "collab-data")
        self.client: TestClient | None = None

    async def asyncTearDown(self) -> None:
        if self.client is not None:
            await self.client.close()
        self.tmpdir.cleanup()

    async def start(self, **kwargs) -> TestClient:
        kwargs.setdefault("tokens_env", "")
        self.app = create_app(self.data_dir, **kwargs)
        self.client = TestClient(TestServer(self.app))
        await self.client.start_server()
        return self.client

    async def ws(self, path: str, headers: dict | None = None):
        assert self.client is not None
        ws = await self.client.ws_connect(path, headers=headers)
        hello = await asyncio.wait_for(ws.receive_json(), timeout=2.0)
        self.assertEqual(hello["type"], "hello")
        return ws, hello

    # ---------------------------------------------------------------- 快照
    async def test_snapshot_cas_and_compaction(self) -> None:
        client = await self.start()
        ops = [make_op("a", 1), make_op("b", 2)]
        resp = await client.post(
            "/api/ops", json={"doc": "roomA", "userId": "alice", "ops": ops}
        )
        self.assertEqual(resp.status, 200)
        self.assertEqual((await resp.json())["latestSeq"], 2)

        # 过期基线：服务端必须拒绝并告知 latestSeq
        stale = await client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "ab", "baseSeq": 0},
        )
        self.assertEqual(stale.status, 409)
        stale_body = await stale.json()
        self.assertEqual(stale_body["latestSeq"], 2)

        # 正确基线：保存快照并压缩 seq<=2 的 ops
        ok = await client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "ab", "baseSeq": 2},
        )
        self.assertEqual(ok.status, 200)
        self.assertEqual((await ok.json())["seq"], 3)

        tail = await client.get("/api/ops", params={"doc": "roomA", "since": 0})
        tail_body = await tail.json()
        self.assertEqual(tail_body["ops"], [])
        self.assertEqual(tail_body["latestSeq"], 3)

        snap = await client.get("/api/snapshot", params={"doc": "roomA"})
        self.assertEqual(await snap.json(), {"text": "ab", "seq": 3})

        # 压缩后新操作紧接快照 seq
        new_op = await client.post(
            "/api/ops", json={"doc": "roomA", "userId": "alice", "ops": [make_op("c", 3)]}
        )
        self.assertEqual((await new_op.json())["seq"], 4)

    async def test_snapshot_quota(self) -> None:
        client = await self.start(max_snapshot_bytes=32)
        too_large = await client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "x" * 100, "baseSeq": 0},
        )
        self.assertEqual(too_large.status, 413)

    async def test_ops_quota(self) -> None:
        client = await self.start(max_ops_per_room=2)
        first = await client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op("a", 1), make_op("b", 2)]},
        )
        self.assertEqual(first.status, 200)
        third = await client.post(
            "/api/ops", json={"doc": "roomA", "userId": "alice", "ops": [make_op("c", 3)]}
        )
        self.assertEqual(third.status, 413)

    async def test_ops_limit_has_more(self) -> None:
        client = await self.start()
        await client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice",
                  "ops": [make_op("a", 1), make_op("b", 2), make_op("c", 3)]},
        )
        page = await client.get("/api/ops", params={"doc": "roomA", "since": 0, "limit": 2})
        body = await page.json()
        self.assertEqual(len(body["ops"]), 2)
        self.assertTrue(body["hasMore"])
        page2 = await client.get("/api/ops", params={"doc": "roomA", "since": 2, "limit": 2})
        body2 = await page2.json()
        self.assertEqual(len(body2["ops"]), 1)
        self.assertFalse(body2["hasMore"])

    # ---------------------------------------------------------------- WS
    async def test_ws_hello_replays_snapshot_tail(self) -> None:
        client = await self.start()
        await client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice",
                  "ops": [make_op("a", 1), make_op("b", 2), make_op("c", 3)]},
        )
        await client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "abc", "baseSeq": 3},
        )
        await client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op("d", 4), make_op("e", 5)]},
        )

        ws, hello = await self.ws("/ws?doc=roomA&userId=carol&since=0")
        try:
            self.assertEqual(hello["snapshot"], {"text": "abc", "seq": 4})
            self.assertEqual([op["text"] for op in hello["ops"]], ["d", "e"])
            self.assertEqual(hello["seq"], 6)
            self.assertFalse(hello["hasMore"])
        finally:
            await ws.close()

    async def test_ws_snapshot_stale_then_broadcast(self) -> None:
        client = await self.start()
        await client.post(
            "/api/ops", json={"doc": "roomA", "userId": "alice", "ops": [make_op("a", 1)]}
        )
        ws1, _ = await self.ws("/ws?doc=roomA&userId=alice")
        ws2, _ = await self.ws("/ws?doc=roomA&userId=bob")
        try:
            await ws1.send_json({"type": "snapshot", "text": "a", "baseSeq": 0})
            err = await asyncio.wait_for(ws1.receive_json(), timeout=2.0)
            self.assertEqual(err["type"], "error")
            self.assertEqual(err["code"], "stale_snapshot")
            self.assertEqual(err["latestSeq"], 1)

            await ws1.send_json({"type": "snapshot", "text": "a", "baseSeq": 1})
            ack = await asyncio.wait_for(ws1.receive_json(), timeout=2.0)
            self.assertEqual(ack["type"], "snapshot")
            self.assertEqual(ack["seq"], 2)
            broadcast = await asyncio.wait_for(ws2.receive_json(), timeout=2.0)
            self.assertEqual(broadcast["type"], "snapshot")
            self.assertEqual(broadcast["seq"], 2)
            self.assertEqual(broadcast["from"], "alice")
            self.assertEqual(broadcast["text"], "a")
        finally:
            await ws1.close()
            await ws2.close()

    # ---------------------------------------------------------------- presence
    async def test_presence_ttl_and_admin_include_stale(self) -> None:
        client = await self.start(tokens_env=ADMIN_ENV, presence_ttl_ms=500)
        await client.post(
            "/api/presence",
            json={"doc": "roomA", "userId": "alice", "displayName": "Alice"},
            headers={"Authorization": "Bearer rw"},
        )
        await asyncio.sleep(0.75)

        alive = await client.get(
            "/api/presence", params={"doc": "roomA"}, headers={"Authorization": "Bearer rw"}
        )
        self.assertEqual(await alive.json(), [])

        stale = await client.get(
            "/api/presence",
            params={"doc": "roomA", "includeStale": 1},
            headers={"Authorization": "Bearer root"},
        )
        body = await stale.json()
        self.assertEqual([item["userId"] for item in body], ["alice"])

        denied = await client.get(
            "/api/presence",
            params={"doc": "roomA", "includeStale": 1},
            headers={"Authorization": "Bearer ro"},
        )
        self.assertEqual(denied.status, 403)

    async def test_presence_sweeper(self) -> None:
        await self.start(presence_ttl_ms=300, sweep_interval_s=1)
        store: Store = self.app[STORE_KEY]
        store.upsert_presence("roomA", "alice", {"displayName": "Alice"})
        await asyncio.sleep(0.4)
        removed = store.sweep_presence()
        self.assertEqual(removed, 1)
        self.assertEqual(store.list_presence("roomA"), [])

    # ---------------------------------------------------------------- 房间/指标/审计
    async def test_rooms_metrics_audit_and_delete(self) -> None:
        client = await self.start(tokens_env=ADMIN_ENV)
        headers = {"Authorization": "Bearer root"}
        await client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op("a", 1), make_op("b", 2)]},
            headers=headers,
        )
        await client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "ab", "baseSeq": 2},
            headers=headers,
        )
        await client.post(
            "/api/presence", json={"doc": "roomA", "userId": "alice"}, headers=headers
        )

        rooms = await client.get("/api/rooms", headers=headers)
        body = await rooms.json()
        self.assertEqual(len(body["rooms"]), 1)
        self.assertEqual(body["rooms"][0]["doc"], "roomA")
        self.assertEqual(body["rooms"][0]["latestSeq"], 3)

        # 非 admin 拒绝
        self.assertEqual((await client.get("/api/rooms", headers={"Authorization": "Bearer ro"})).status, 403)

        metrics = await client.get("/api/metrics", headers=headers)
        metrics_body = await metrics.json()
        self.assertEqual(metrics_body["version"], "5.7.0")
        self.assertEqual(metrics_body["rooms"], 1)
        self.assertGreater(metrics_body["dbBytes"], 0)

        audit = await client.get("/api/audit", params={"doc": "roomA"}, headers=headers)
        events = (await audit.json())["events"]
        actions = {event["action"] for event in events}
        self.assertIn("ops", actions)
        self.assertIn("snapshot", actions)

        deleted = await client.delete("/api/rooms/roomA", headers=headers)
        self.assertEqual(deleted.status, 200)
        deleted_body = await deleted.json()
        self.assertTrue(Path(deleted_body["archive"]).exists())
        self.assertEqual(deleted_body["deleted"]["ops"], 0)

        snap = await client.get("/api/snapshot", params={"doc": "roomA"}, headers=headers)
        self.assertEqual(await snap.json(), {"text": "", "seq": 0})

        again = await client.delete("/api/rooms/roomA", headers=headers)
        self.assertEqual(again.status, 200)
        self.assertEqual((await again.json())["deleted"], {})

    # ---------------------------------------------------------------- token 文件
    async def test_token_file_expiry_and_hot_reload(self) -> None:
        token_file = Path(self.tmpdir.name) / "tokens.json"
        token_file.write_text(
            json.dumps(
                {
                    "tokens": [
                        {"token": "root", "permission": "admin", "rooms": ["*"]},
                        {"token": "old", "permission": "readwrite", "rooms": ["*"],
                         "expiresAt": time.time() - 60},
                    ]
                }
            ),
            encoding="utf-8",
        )
        client = await self.start(tokens_env="", tokens_file=str(token_file))

        expired = await client.get(
            "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer old"}
        )
        self.assertEqual(expired.status, 401)
        self.assertEqual((await expired.json())["error"], "token expired")

        time.sleep(0.05)
        token_file.write_text(
            json.dumps(
                {
                    "tokens": [
                        {"token": "root", "permission": "admin", "rooms": ["*"]},
                        {"token": "new", "permission": "readwrite", "rooms": ["*"]},
                    ]
                }
            ),
            encoding="utf-8",
        )
        fresh = await client.get(
            "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer new"}
        )
        self.assertEqual(fresh.status, 200)
        gone = await client.get(
            "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer old"}
        )
        self.assertEqual(gone.status, 401)

    async def test_auth_rate_limit(self) -> None:
        client = await self.start(
            tokens_env="rw:readwrite:roomA",
            auth_max_failures=3,
            auth_failure_window_s=60,
        )
        for _ in range(3):
            resp = await client.get(
                "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer bad"}
            )
            self.assertEqual(resp.status, 401)
        limited = await client.get(
            "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer bad"}
        )
        self.assertEqual(limited.status, 429)

        # 成功请求清零计数（换一个来源无法模拟，这里直接用正确 token 验证不再 429）
        ok = await client.get(
            "/api/ops", params={"doc": "roomA"}, headers={"Authorization": "Bearer rw"}
        )
        self.assertEqual(ok.status, 200)


if __name__ == "__main__":
    unittest.main()