"""A small JMAP client (RFC 8620, RFC 8621): just what the bridge needs.

Stalwart takes HTTP Basic auth with an app password, never the real password."""

from __future__ import annotations

from typing import Any
from urllib.parse import urlsplit, urlunsplit

import httpx

CORE = "urn:ietf:params:jmap:core"
MAIL = "urn:ietf:params:jmap:mail"
USING = [CORE, MAIL]


class JmapError(Exception):
    """The server refused a request or a method call."""


class JmapClient:
    def __init__(
        self,
        base_url: str,
        username: str,
        password: str,
        *,
        transport: httpx.AsyncBaseTransport | None = None,
        timeout: float = 30.0,
    ) -> None:
        self._base = base_url.rstrip("/")
        self._http = httpx.AsyncClient(
            auth=httpx.BasicAuth(username, password),
            transport=transport,
            timeout=timeout,
            follow_redirects=True,
        )
        self._api_url: str | None = None
        self._account_id: str | None = None

    async def aclose(self) -> None:
        await self._http.aclose()

    async def _load_session(self) -> None:
        response = await self._http.get(f"{self._base}/.well-known/jmap")
        if response.status_code == 401:
            raise JmapError("Stalwart rejected the login (check the app password)")
        response.raise_for_status()
        session = response.json()
        self._account_id = session["primaryAccounts"][MAIL]
        # The session names the server by its public hostname; keep talking to
        # the address we were given and take only the path.
        api = urlsplit(session["apiUrl"])
        base = urlsplit(self._base)
        self._api_url = urlunsplit((base.scheme, base.netloc, api.path, api.query, ""))

    async def account_id(self) -> str:
        if self._account_id is None:
            await self._load_session()
        assert self._account_id is not None
        return self._account_id

    async def call(self, *method_calls: tuple[str, dict[str, Any]]) -> list[dict[str, Any]]:
        """Send method calls in one request; call ids are "0", "1", … for back-references.

        Returns each call's arguments, and raises JmapError on any method error."""
        account_id = await self.account_id()
        body = {
            "using": USING,
            "methodCalls": [
                [name, {"accountId": account_id, **args}, str(i)]
                for i, (name, args) in enumerate(method_calls)
            ],
        }
        response = await self._http.post(self._api_url, json=body)
        if response.status_code == 401:
            raise JmapError("Stalwart rejected the login (check the app password)")
        if response.status_code >= 400:
            raise JmapError(f"JMAP request failed ({response.status_code}): {response.text[:300]}")
        results = []
        for name, args, call_id in response.json()["methodResponses"]:
            if name == "error":
                detail = args.get("description") or args.get("type", "unknown error")
                raise JmapError(f"JMAP call {call_id} failed: {detail}")
            results.append(args)
        return results
