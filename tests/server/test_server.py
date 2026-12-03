"""v5.0 协作服务端测试（aiohttp test_utils + unittest.IsolatedAsyncioTestCase）。

运行：python -m unittest discover -s tests/server -v
"""

from __future__ import annotations

import asyncio
import os
import tempfile
import unittest

from aiohttp.test_utils import TestClient, TestServer

from server.app import create_app


def make_op(text: str = "a", counter: int = 1) -> dict:
    """构造一个 v4 客户端风格的 insert 操作。"""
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


class ServerTestCase(unittest.IsolatedAsyncioTestCase):
    """匿名开发模式下的基础测试夹具。"""

    async def asyncSetUp(self) -> None:
        self.tmpdir = tempfile.TemporaryDirectory()
        self.data_dir = os.path.join(self.tmpdir.name, "collab-data")
        self.app = create_app(self.data_dir, tokens_env="")
        self.client = TestClient(TestServer(self.app))
        await self.client.start_server()

    async def asyncTearDown(self) -> None:
        await self.client.close()
        self.tmpdir.cleanup()

    async def expect_no_message(self, ws) -> None:
        """断言一段时间内没有消息（超时视为通过）。"""
        with self.assertRaises(asyncio.TimeoutError):
            await asyncio.wait_for(ws.receive(), timeout=0.3)

    # ---------------------------------------------------------------- 1
    async def test_health(self) -> None:
        async with self.client.get("/api/health") as resp:
            self.assertEqual(resp.status, 200)
            body = await resp.json()
        self.assertEqual(body["status"], "ok")
        self.assertEqual(body["version"], "5.7.0")

    # ---------------------------------------------------------------- 2
    async def test_presence_roundtrip(self) -> None:
        presence = {
            "doc": "roomA",
            "userId": "alice",
            "displayName": "Alice",
            "color": "#ff0000",
            "filePath": "main.md",
            "cursorPos": 7,
            "anchorPos": 3,
            "lastSeenMs": 1234567890,
        }
        async with self.client.post("/api/presence", json=presence) as resp:
            self.assertEqual(resp.status, 200)

        async with self.client.get("/api/presence", params={"doc": "roomA"}) as resp:
            self.assertEqual(resp.status, 200)
            body = await resp.json()
        self.assertIsInstance(body, list)
        self.assertEqual(len(body), 1)
        self.assertEqual(body[0]["userId"], "alice")
        self.assertEqual(body[0]["displayName"], "Alice")
        self.assertEqual(body[0]["cursorPos"], 7)
        self.assertEqual(body[0]["lastSeenMs"], 1234567890)

        # v4 兼容：POST 不带 doc 时以 userId 作为房间名
        async with self.client.post(
            "/api/presence", json={"userId": "bob", "displayName": "Bob"}
        ) as resp:
            self.assertEqual(resp.status, 200)
        async with self.client.get("/api/presence", params={"doc": "bob"}) as resp:
            body = await resp.json()
        self.assertEqual([p["userId"] for p in body], ["bob"])

    # ---------------------------------------------------------------- 3
    async def test_ops_since_and_seq(self) -> None:
        ops = [make_op("a", 1), make_op("b", 2)]
        async with self.client.post(
            "/api/ops", json={"doc": "roomA", "userId": "alice", "ops": ops}
        ) as resp:
            self.assertEqual(resp.status, 200)
            first = await resp.json()
        self.assertEqual(first["seq"], 2)
        self.assertEqual(first["latestSeq"], 2)

        async with self.client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "bob", "ops": [make_op("c", 3)]},
        ) as resp:
            second = await resp.json()
        self.assertEqual(second["seq"], 3)
        self.assertEqual(second["latestSeq"], 3)

        async with self.client.get(
            "/api/ops", params={"doc": "roomA", "since": 1}
        ) as resp:
            body = await resp.json()
        self.assertEqual(body["latestSeq"], 3)
        self.assertEqual(len(body["ops"]), 2)
        self.assertEqual([op["seq"] for op in body["ops"]], [2, 3])
        self.assertEqual(body["ops"][0]["text"], "b")

        async with self.client.get(
            "/api/ops", params={"doc": "roomA", "since": 3}
        ) as resp:
            body = await resp.json()
        self.assertEqual(body["ops"], [])
        self.assertEqual(body["latestSeq"], 3)

    # ---------------------------------------------------------------- 4
    async def test_snapshot(self) -> None:
        async with self.client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "hello world", "baseSeq": 0},
        ) as resp:
            self.assertEqual(resp.status, 200)
            saved = await resp.json()
        self.assertEqual(saved["seq"], 1)

        async with self.client.get("/api/snapshot", params={"doc": "roomA"}) as resp:
            body = await resp.json()
        self.assertEqual(body, {"text": "hello world", "seq": 1})

        # snapshot 推进 seq：后续 ops 从 2 开始
        async with self.client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op()]},
        ) as resp:
            op_result = await resp.json()
        self.assertEqual(op_result["seq"], 2)

        # 不存在的房间返回空快照
        async with self.client.get("/api/snapshot", params={"doc": "missing"}) as resp:
            body = await resp.json()
        self.assertEqual(body, {"text": "", "seq": 0})

    # ---------------------------------------------------------------- 5
    async def test_room_isolation(self) -> None:
        await self.client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op("A", 1)]},
        )
        await self.client.post(
            "/api/ops",
            json={"doc": "roomB", "userId": "bob", "ops": [make_op("B", 2)]},
        )
        await self.client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "snapshot-A", "baseSeq": 1},
        )
        await self.client.post(
            "/api/presence", json={"doc": "roomA", "userId": "alice", "displayName": "A"}
        )

        async with self.client.get("/api/ops", params={"doc": "roomA", "since": 0}) as resp:
            a_ops = await resp.json()
        async with self.client.get("/api/ops", params={"doc": "roomB", "since": 0}) as resp:
            b_ops = await resp.json()
        # roomA 的快照已覆盖并压缩 seq<=1 的 ops，所以增量只剩空；roomB 未压缩
        self.assertEqual([op["text"] for op in a_ops["ops"]], [])
        self.assertEqual([op["text"] for op in b_ops["ops"]], ["B"])
        # roomA 另存了快照，快照也推进 seq，所以最新 seq 为 2
        self.assertEqual(a_ops["latestSeq"], 2)
        self.assertEqual(b_ops["latestSeq"], 1)

        async with self.client.get("/api/snapshot", params={"doc": "roomB"}) as resp:
            b_snapshot = await resp.json()
        self.assertEqual(b_snapshot, {"text": "", "seq": 0})

        async with self.client.get("/api/presence", params={"doc": "roomB"}) as resp:
            b_presence = await resp.json()
        self.assertEqual(b_presence, [])

    # ---------------------------------------------------------------- 6
    async def test_websocket_hello_broadcast_and_presence(self) -> None:
        ws1 = await self.client.ws_connect("/ws?doc=roomA&userId=alice")
        try:
            hello1 = await ws1.receive_json()
            self.assertEqual(hello1["type"], "hello")
            self.assertEqual(hello1["seq"], 0)
            self.assertEqual(hello1["presence"], [])
            self.assertEqual(hello1["snapshot"], {"text": "", "seq": 0})

            ws2 = await self.client.ws_connect("/ws?doc=roomB&userId=bob")
            try:
                hello2 = await ws2.receive_json()
                self.assertEqual(hello2["type"], "hello")

                # 同房间第二个连接
                ws3 = await self.client.ws_connect("/ws?doc=roomA&userId=carol")
                try:
                    hello3 = await ws3.receive_json()
                    self.assertEqual(hello3["type"], "hello")

                    await ws1.send_json(
                        {"type": "ops", "ops": [make_op("X", 1)]}
                    )
                    broadcast = await asyncio.wait_for(ws3.receive_json(), timeout=2.0)
                    self.assertEqual(broadcast["type"], "ops")
                    self.assertEqual(broadcast["seq"], 1)
                    self.assertEqual(broadcast["from"], "alice")
                    self.assertEqual(broadcast["ops"][0]["text"], "X")

                    # 跨房间不串：roomB 的连接不应收到 roomA 的操作
                    await self.expect_no_message(ws2)
                    # 发送者不收到自己的广播
                    await self.expect_no_message(ws1)

                    # since 增量补发
                    await ws3.send_json({"type": "hello", "since": 0})
                    catchup = await asyncio.wait_for(ws3.receive_json(), timeout=2.0)
                    self.assertEqual(catchup["type"], "ops")
                    self.assertEqual(catchup["seq"], 1)
                    self.assertEqual(len(catchup["ops"]), 1)

                    # presence 广播给房间内所有连接（含发送者）
                    await ws3.send_json(
                        {"type": "presence", "displayName": "Carol", "cursorPos": 12}
                    )
                    for ws in (ws1, ws3):
                        msg = await asyncio.wait_for(ws.receive_json(), timeout=2.0)
                        self.assertEqual(msg["type"], "presence")
                        names = [p["userId"] for p in msg["presence"]]
                        self.assertIn("carol", names)
                    await self.expect_no_message(ws2)
                finally:
                    await ws3.close()
            finally:
                await ws2.close()
        finally:
            await ws1.close()

    # ---------------------------------------------------------------- 7
    async def test_readonly_token_and_auth(self) -> None:
        token_env = "ro:readonly:roomA;rw:readwrite:roomA"
        auth_app = create_app(self.data_dir, tokens_env=token_env)
        auth_client = TestClient(TestServer(auth_app))
        await auth_client.start_server()
        try:
            ro_headers = {"Authorization": "Bearer ro"}
            rw_headers = {"Authorization": "Bearer rw"}

            # 缺失/非法 token → 401
            self.assertEqual((await auth_client.get("/api/ops")).status, 401)
            bad = await auth_client.get(
                "/api/ops", headers={"Authorization": "Bearer nope"}
            )
            self.assertEqual(bad.status, 401)

            # readonly 可 GET，不可 POST ops/snapshot → 403
            self.assertEqual(
                (
                    await auth_client.get(
                        "/api/ops", params={"doc": "roomA"}, headers=ro_headers
                    )
                ).status,
                200,
            )
            resp = await auth_client.post(
                "/api/ops",
                json={"doc": "roomA", "userId": "x", "ops": [make_op()]},
                headers=ro_headers,
            )
            self.assertEqual(resp.status, 403)
            resp = await auth_client.post(
                "/api/snapshot",
                json={"doc": "roomA", "text": "x", "baseSeq": 0},
                headers=ro_headers,
            )
            self.assertEqual(resp.status, 403)

            # 无房间权限 → 403
            resp = await auth_client.get(
                "/api/ops", params={"doc": "roomB"}, headers=ro_headers
            )
            self.assertEqual(resp.status, 403)

            # query token 也支持
            resp = await auth_client.get("/api/ops", params={"doc": "roomA", "token": "ro"})
            self.assertEqual(resp.status, 200)

            # readonly WS 可收 hello，但发 ops 无广播
            ws_ro = await auth_client.ws_connect("/ws?doc=roomA&userId=ro&token=ro")
            ws_rw = await auth_client.ws_connect("/ws?doc=roomA&userId=rw&token=rw")
            try:
                self.assertEqual((await ws_ro.receive_json())["type"], "hello")
                self.assertEqual((await ws_rw.receive_json())["type"], "hello")
                await ws_ro.send_json({"type": "ops", "ops": [make_op("denied", 9)]})
                err = await asyncio.wait_for(ws_ro.receive_json(), timeout=2.0)
                self.assertEqual(err["type"], "error")
                await self.expect_no_message(ws_rw)
            finally:
                await ws_ro.close()
                await ws_rw.close()

            # readwrite WS 写入正常，readonly WS 能收到广播
            ws_ro2 = await auth_client.ws_connect("/ws?doc=roomA&userId=ro2&token=ro")
            ws_rw2 = await auth_client.ws_connect("/ws?doc=roomA&userId=rw2&token=rw")
            try:
                await ws_ro2.receive_json()
                await ws_rw2.receive_json()
                await ws_rw2.send_json({"type": "ops", "ops": [make_op("granted", 10)]})
                msg = await asyncio.wait_for(ws_ro2.receive_json(), timeout=2.0)
                self.assertEqual(msg["type"], "ops")
                self.assertEqual(msg["from"], "rw2")
            finally:
                await ws_ro2.close()
                await ws_rw2.close()
        finally:
            await auth_client.close()

    # ---------------------------------------------------------------- 8
    async def test_restart_recovery(self) -> None:
        await self.client.post(
            "/api/ops",
            json={"doc": "roomA", "userId": "alice", "ops": [make_op("a", 1), make_op("b", 2)]},
        )
        await self.client.post(
            "/api/snapshot",
            json={"doc": "roomA", "userId": "alice", "text": "persisted", "baseSeq": 2},
        )

        # 关闭第一个 app（触发 store.close），用同一数据目录新建 app 模拟重启
        await self.client.close()
        restarted = create_app(self.data_dir, tokens_env="")
        client2 = TestClient(TestServer(restarted))
        await client2.start_server()
        try:
            async with client2.get("/api/ops", params={"doc": "roomA", "since": 0}) as resp:
                ops_body = await resp.json()
            # 快照 baseSeq=2 已覆盖并压缩两条 ops；latestSeq 仍由快照推进到 3
            self.assertEqual(len(ops_body["ops"]), 0)
            self.assertEqual(ops_body["latestSeq"], 3)

            async with client2.get("/api/snapshot", params={"doc": "roomA"}) as resp:
                snapshot = await resp.json()
            self.assertEqual(snapshot, {"text": "persisted", "seq": 3})

            # seq 不回退：新操作从 4 开始
            async with client2.post(
                "/api/ops",
                json={"doc": "roomA", "userId": "bob", "ops": [make_op("c", 3)]},
            ) as resp:
                new_result = await resp.json()
            self.assertEqual(new_result["seq"], 4)
        finally:
            await client2.close()


if __name__ == "__main__":
    unittest.main()
