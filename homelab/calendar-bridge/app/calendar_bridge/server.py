"""MCP server exposing iCloud Calendar to Claude, behind GitHub OAuth.

Auth: FastMCP's GitHubProvider is an OAuth proxy. Claude registers itself
with this server (DCR, or CIMD), the user signs in with GitHub, and this
server hands Claude its own token. On every request the GitHub identity
behind that token is checked against ALLOWED_GITHUB_LOGINS, so anyone else
who signs in gets a 401 and can't call a tool.
"""

from __future__ import annotations

import logging
import os
from typing import Annotated

from fastmcp import FastMCP
from fastmcp.server.auth import AccessToken
from fastmcp.server.auth.providers.github import GitHubProvider
from mcp.types import ToolAnnotations
from pydantic import Field
from starlette.requests import Request
from starlette.responses import PlainTextResponse

from calendar_bridge.icloud import ICloudCalendar, ICloudSettings, parse_when

logger = logging.getLogger("calendar_bridge")

# Where Claude sends the OAuth redirect: the hosted apps use the first, Claude
# Code uses a loopback address on a random port.
CLAUDE_REDIRECT_URIS = [
    "https://claude.ai/api/mcp/auth_callback",
    "http://localhost:*/callback",
    "http://127.0.0.1:*/callback",
]


class AllowlistGitHubProvider(GitHubProvider):
    """GitHubProvider that only accepts tokens for the listed GitHub logins."""

    def __init__(self, *, allowed_logins: list[str], **kwargs) -> None:
        self._allowed_logins = {login.strip().lower() for login in allowed_logins if login.strip()}
        if not self._allowed_logins:
            raise ValueError("ALLOWED_GITHUB_LOGINS must name at least one GitHub user")
        super().__init__(**kwargs)

    async def load_access_token(self, token: str) -> AccessToken | None:
        access = await super().load_access_token(token)
        if access is None:
            return None
        login = str(access.claims.get("login") or "").lower()
        if login not in self._allowed_logins:
            logger.warning("Rejected a token for GitHub user %r (not in the allowlist)", login)
            return None
        return access


def build_auth() -> AllowlistGitHubProvider:
    return AllowlistGitHubProvider(
        allowed_logins=os.environ["ALLOWED_GITHUB_LOGINS"].split(","),
        client_id=os.environ["GITHUB_CLIENT_ID"],
        client_secret=os.environ["GITHUB_CLIENT_SECRET"],
        base_url=os.environ["PUBLIC_URL"],
        # Only the GitHub identity is needed; no repo or write access.
        required_scopes=["read:user"],
        jwt_signing_key=os.environ["JWT_SIGNING_KEY"],
        allowed_client_redirect_uris=CLAUDE_REDIRECT_URIS,
        # GitHub is asked about each token at most every 5 minutes.
        cache_ttl_seconds=300,
    )


def build_server(calendar: ICloudCalendar, auth: GitHubProvider | None) -> FastMCP:
    mcp = FastMCP(
        name="iCloud Calendar",
        instructions=(
            "Reads and adds events in Austin's iCloud Calendar. Times are ISO 8601; "
            f"a time without an offset is read in {calendar.timezone.key}. "
            "Call list_calendars first to get calendar ids."
        ),
        auth=auth,
    )

    @mcp.tool(annotations=ToolAnnotations(title="List calendars", readOnlyHint=True))
    def list_calendars() -> list[dict[str, str]]:
        """List the iCloud calendars that hold events, with the id each tool takes."""
        return calendar.list_calendars()

    @mcp.tool(annotations=ToolAnnotations(title="List events", readOnlyHint=True))
    def list_events(
        start: Annotated[str, Field(description="Start of the range, ISO 8601 date or datetime")],
        end: Annotated[str, Field(description="End of the range (exclusive), ISO 8601 date or datetime")],
        calendar_ids: Annotated[
            list[str] | None, Field(description="Only these calendars; all calendars if omitted")
        ] = None,
    ) -> list[dict]:
        """List events between start and end. Recurring events come back as single occurrences."""
        tz = calendar.timezone
        return calendar.list_events(parse_when(start, tz), parse_when(end, tz), calendar_ids)

    @mcp.tool(
        annotations=ToolAnnotations(
            title="Add event", readOnlyHint=False, destructiveHint=False, idempotentHint=False
        )
    )
    def create_event(
        calendar_id: Annotated[str, Field(description="Calendar id from list_calendars")],
        summary: Annotated[str, Field(description="Event title")],
        start: Annotated[
            str, Field(description="ISO 8601 datetime, or a date (YYYY-MM-DD) for an all-day event")
        ],
        end: Annotated[
            str | None,
            Field(
                description=(
                    "Same kind as start. Defaults to one hour later, or for all-day "
                    "events to the next day (the end date is exclusive)"
                )
            ),
        ] = None,
        location: str | None = None,
        description: str | None = None,
    ) -> dict:
        """Add a new event. This never changes or deletes existing events."""
        tz = calendar.timezone
        return calendar.create_event(
            calendar_id,
            summary,
            parse_when(start, tz),
            parse_when(end, tz) if end else None,
            location=location,
            description=description,
        )

    @mcp.custom_route("/healthz", methods=["GET"])
    async def healthz(_: Request) -> PlainTextResponse:
        return PlainTextResponse("ok")

    return mcp


def main() -> None:
    logging.basicConfig(level=os.environ.get("LOG_LEVEL", "INFO"))
    calendar = ICloudCalendar(ICloudSettings.from_env())
    mcp = build_server(calendar, build_auth())
    # Tailscale Funnel proxies the public HTTPS address to this local port.
    mcp.run(
        transport="http",
        host=os.environ.get("HOST", "127.0.0.1"),
        port=int(os.environ.get("PORT", "8000")),
    )


if __name__ == "__main__":
    main()
