"""协作服务端 v5.7：token 解析、权限校验、热加载与失败限流。

配置来源（可同时使用，文件优先覆盖同名 token）：
1. 环境变量 PAPERSTUDIO_COLLAB_TOKENS：
       token1:readwrite:roomA,roomB;token2:readonly:*
2. token 文件（PAPERSTUDIO_COLLAB_TOKENS_FILE，默认 ./collab-tokens.json）：
       {
         "tokens": [
           {"token": "alice", "permission": "readwrite",
            "rooms": ["thesis-A"], "expiresAt": 1760000000, "name": "Alice"},
           {"token": "root", "permission": "admin", "rooms": ["*"]}
         ]
       }

- 权限：readwrite（自己房间内读写）、readonly（只读）、admin（所有房间读写）。
- 房间列表支持 ``*`` 通配符；admin 自动拥有所有房间权限。
- expiresAt 为 Unix 秒（也接受毫秒）；0/缺省表示不过期。
- 未配置任何 token 时进入开发模式，允许匿名读写，并打印警告日志。
- 失败限流：同一来源在窗口内连续认证失败超过阈值返回 429，成功一次即清零。
"""

from __future__ import annotations

import json
import logging
import os
import time
from collections import deque
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Mapping

logger = logging.getLogger("paperstudio.collab.auth")

TOKEN_ENV = "PAPERSTUDIO_COLLAB_TOKENS"
TOKEN_FILE_ENV = "PAPERSTUDIO_COLLAB_TOKENS_FILE"
MAX_FAILURES_ENV = "PAPERSTUDIO_AUTH_MAX_FAILURES"
FAILURE_WINDOW_ENV = "PAPERSTUDIO_AUTH_FAILURE_WINDOW_SEC"

_PERMISSION_ALIASES = {
    "rw": "readwrite",
    "write": "readwrite",
    "readwrite": "readwrite",
    "ro": "readonly",
    "read": "readonly",
    "readonly": "readonly",
    "admin": "admin",
}


@dataclass(frozen=True)
class Principal:
    """一个已认证请求方的权限快照。"""

    token: str
    permission: str
    rooms: frozenset[str] = field(default_factory=frozenset)
    wildcard: bool = False
    expires_at: float = 0.0
    name: str = ""

    @property
    def can_write(self) -> bool:
        return self.permission in ("readwrite", "admin")

    @property
    def is_admin(self) -> bool:
        return self.permission == "admin"

    def allows_room(self, room: str) -> bool:
        return self.wildcard or self.permission == "admin" or room in self.rooms

    def is_expired(self, now: float | None = None) -> bool:
        return self.expires_at > 0 and (now if now is not None else time.time()) >= self.expires_at


def _permission(value: Any) -> str:
    return _PERMISSION_ALIASES.get(str(value or "").strip().lower(), "readonly")


def _rooms(value: Any) -> tuple[frozenset[str], bool]:
    if isinstance(value, str):
        raw = [part.strip() for part in value.split(",")]
    elif isinstance(value, (list, tuple, set)):
        raw = [str(part).strip() for part in value]
    else:
        raw = []
    rooms = frozenset(part for part in raw if part)
    return rooms, "*" in rooms


def _expires_at(value: Any) -> float:
    try:
        number = float(value)
    except (TypeError, ValueError):
        return 0.0
    if number <= 0:
        return 0.0
    # 大于 1e12 视为毫秒时间戳
    if number > 1e12:
        number /= 1000.0
    return number


def parse_tokens(raw: str | None) -> dict[str, Principal]:
    """把 ``token:perm:rooms;...`` 形式的字符串解析为 token -> Principal。

    解析时容忍空白与空片段；无法识别的权限按 readonly 处理，避免误放权。
    """
    principals: dict[str, Principal] = {}
    if not raw:
        return principals
    for entry in raw.split(";"):
        entry = entry.strip()
        if not entry:
            continue
        parts = entry.split(":", 2)
        if len(parts) < 2:
            logger.warning("忽略格式错误的 token 配置项: %s", entry)
            continue
        token = parts[0].strip()
        if not token:
            logger.warning("忽略空 token 配置项")
            continue
        permission = _permission(parts[1])
        room_part = parts[2].strip() if len(parts) == 3 else "*"
        rooms, wildcard = _rooms(room_part)
        principals[token] = Principal(
            token=token,
            permission=permission,
            rooms=rooms,
            wildcard=wildcard or permission == "admin",
        )
    return principals


def parse_token_file(raw: str) -> dict[str, Principal]:
    """解析 JSON token 文件；结构见模块 docstring。解析失败抛 ValueError。"""
    try:
        data = json.loads(raw)
    except (TypeError, ValueError) as exc:
        raise ValueError("invalid token file JSON") from exc
    entries: Any = data.get("tokens") if isinstance(data, dict) else data
    if not isinstance(entries, list):
        raise ValueError("token file must contain a 'tokens' array")
    principals: dict[str, Principal] = {}
    for item in entries:
        if not isinstance(item, dict):
            logger.warning("忽略非对象 token 条目: %r", item)
            continue
        token = str(item.get("token") or "").strip()
        if not token:
            logger.warning("忽略空 token 条目")
            continue
        permission = _permission(item.get("permission") or item.get("perm") or item.get("role"))
        rooms, wildcard = _rooms(item.get("rooms", "*"))
        principals[token] = Principal(
            token=token,
            permission=permission,
            rooms=rooms,
            wildcard=wildcard or permission == "admin",
            expires_at=_expires_at(item.get("expiresAt", item.get("expires_at", 0))),
            name=str(item.get("name") or ""),
        )
    return principals


def token_from_request(headers: Mapping[str, str], query: Mapping[str, str]) -> str | None:
    """从 Authorization: Bearer <token> 或 query 参数 token 提取 token。

    Authorization 头优先；非 Bearer 的头被忽略。
    """
    header = ""
    for key, value in headers.items():
        if key.lower() == "authorization":
            header = value
            break
    if header.strip():
        parts = header.strip().split(None, 1)
        if len(parts) == 2 and parts[0].lower() == "bearer" and parts[1].strip():
            return parts[1].strip()
    token = query.get("token")
    return token.strip() if token and token.strip() else None


class FailureLimiter:
    """按来源记录认证失败次数，窗口内超阈值即拒绝。"""

    def __init__(self, max_failures: int = 10, window_s: float = 60.0) -> None:
        self.max_failures = max(1, int(max_failures))
        self.window_s = max(1.0, float(window_s))
        self._failures: dict[str, deque[float]] = {}

    def allowed(self, key: str, now: float | None = None) -> bool:
        now = now if now is not None else time.time()
        bucket = self._failures.get(key)
        if not bucket:
            return True
        cutoff = now - self.window_s
        while bucket and bucket[0] < cutoff:
            bucket.popleft()
        if not bucket:
            self._failures.pop(key, None)
            return True
        return len(bucket) < self.max_failures

    def record_failure(self, key: str, now: float | None = None) -> None:
        now = now if now is not None else time.time()
        bucket = self._failures.setdefault(key, deque())
        bucket.append(now)
        cutoff = now - self.window_s
        while bucket and bucket[0] < cutoff:
            bucket.popleft()

    def reset(self, key: str) -> None:
        self._failures.pop(key, None)


def _env_int(name: str, default: int) -> int:
    try:
        value = int(os.environ.get(name, ""))
    except (TypeError, ValueError):
        return default
    return value if value > 0 else default


class AuthManager:
    """集中管理 token 配置、热加载与请求级授权。"""

    def __init__(
        self,
        tokens_env: str | None = None,
        *,
        tokens_file: str | Path | None = None,
        max_failures: int | None = None,
        failure_window_s: float | None = None,
    ) -> None:
        if tokens_env is None:
            tokens_env = os.environ.get(TOKEN_ENV, "")
        self._file_path = Path(
            tokens_file
            if tokens_file is not None
            else os.environ.get(TOKEN_FILE_ENV, "")
            or ""
        ) if (tokens_file or os.environ.get(TOKEN_FILE_ENV)) else None
        self._file_mtime_ns: int = -1
        self._principals: dict[str, Principal] = {}
        self._env_principals: dict[str, Principal] = {}
        self._expired_tokens: set[str] = set()
        self.anonymous_mode = True
        self._load_env(tokens_env)
        self._reload_file(force=True)
        self.anonymous_mode = not self._principals
        self.limiter = FailureLimiter(
            max_failures
            if max_failures is not None
            else _env_int(MAX_FAILURES_ENV, 10),
            failure_window_s
            if failure_window_s is not None
            else float(_env_int(FAILURE_WINDOW_ENV, 60)),
        )
        if self.anonymous_mode:
            logger.warning(
                "未配置 %s 或 token 文件，当前为开发模式：允许匿名读写。"
                "生产环境必须配置 token 并启用 TLS。",
                TOKEN_ENV,
            )
        else:
            logger.info("已加载 %d 个协作 token", len(self._principals))

    # ------------------------------------------------------------ 配置加载
    def _load_env(self, raw: str) -> None:
        for token, principal in parse_tokens(raw).items():
            self._env_principals[token] = principal
            self._principals[token] = principal

    def _reload_file(self, *, force: bool = False) -> None:
        path = self._file_path
        if path is None:
            return
        try:
            stat = path.stat()
        except OSError:
            return
        if not force and stat.st_mtime_ns == self._file_mtime_ns:
            return
        try:
            raw = path.read_text(encoding="utf-8")
            loaded = parse_token_file(raw)
        except (OSError, ValueError) as exc:
            logger.warning("token 文件加载失败，保留旧配置: %s", exc)
            self._file_mtime_ns = stat.st_mtime_ns
            return
        # 文件覆盖同名 token；文件中删除的 token 也一并移除（环境变量条目除外）
        merged = dict(self._env_principals)
        merged.update(loaded)
        self._principals = merged
        if merged:
            self.anonymous_mode = False
        self._file_mtime_ns = stat.st_mtime_ns
        logger.info("token 文件已热加载，共 %d 个 token", len(loaded))

    def _lookup(self, token: str | None) -> tuple[Principal | None, bool]:
        """返回 (principal, 是否过期)。热加载在每次查找时检查 mtime。"""
        self._reload_file()
        if self.anonymous_mode:
            return Principal(token="", permission="admin", wildcard=True), False
        if not token:
            return None, False
        principal = self._principals.get(token)
        if principal is None:
            return None, False
        if principal.is_expired():
            self._expired_tokens.add(token)
            return None, True
        self._expired_tokens.discard(token)
        return principal, False

    # ------------------------------------------------------------ 限流
    def allow_attempt(self, source: str) -> bool:
        return self.limiter.allowed(source)

    def record_failure(self, source: str) -> None:
        self.limiter.record_failure(source)

    def record_success(self, source: str) -> None:
        self.limiter.reset(source)

    # ------------------------------------------------------------ 授权
    def resolve(self, token: str | None) -> Principal | None:
        """返回 token 对应的 Principal；无 token/非法/过期 token 返回 None。"""
        principal, _expired = self._lookup(token)
        return principal

    def authorize(
        self, token: str | None, room: str, *, write: bool = False
    ) -> tuple[bool, int, str]:
        """校验对某个房间的访问权限。

        返回 (是否允许, HTTP 状态码, 错误信息)。
        401：缺失/非法/过期 token；403：token 无权访问房间或权限不足。
        """
        principal, expired = self._lookup(token)
        if principal is None:
            if expired:
                return False, 401, "token expired"
            return False, 401, "missing or invalid token"
        if not principal.allows_room(room):
            return False, 403, f"no access to room '{room}'"
        if write and not principal.can_write:
            return False, 403, "read-only token cannot perform write operations"
        return True, 200, ""