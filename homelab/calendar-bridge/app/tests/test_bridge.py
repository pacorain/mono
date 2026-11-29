from datetime import date, datetime
from unittest.mock import AsyncMock, patch
from zoneinfo import ZoneInfo

import pytest
from fastmcp.server.auth import AccessToken
from fastmcp.server.auth.providers.github import GitHubProvider

from calendar_bridge.icloud import parse_when
from calendar_bridge.server import CLAUDE_REDIRECT_URIS, AllowlistGitHubProvider

TZ = ZoneInfo("America/Indiana/Indianapolis")


def test_parse_when_date_is_all_day():
    assert parse_when("2026-12-01", TZ) == date(2026, 12, 1)


def test_parse_when_naive_datetime_uses_local_zone():
    parsed = parse_when("2026-12-01T09:30", TZ)
    assert parsed == datetime(2026, 12, 1, 9, 30, tzinfo=TZ)


def test_parse_when_keeps_explicit_offset():
    parsed = parse_when("2026-12-01T14:30:00+00:00", TZ)
    assert parsed.utcoffset().total_seconds() == 0


@pytest.fixture
def provider(tmp_path, monkeypatch):
    monkeypatch.setenv("FASTMCP_HOME", str(tmp_path))
    return AllowlistGitHubProvider(
        allowed_logins=["PacoRain"],
        client_id="id",
        client_secret="secret",
        base_url="https://calendar-bridge.example.ts.net",
        jwt_signing_key="k" * 40,
        allowed_client_redirect_uris=CLAUDE_REDIRECT_URIS,
    )


def _token(login: str) -> AccessToken:
    return AccessToken(token="t", client_id="c", scopes=["read:user"], claims={"login": login})


async def test_allowlisted_login_passes(provider):
    with patch.object(GitHubProvider, "load_access_token", AsyncMock(return_value=_token("pacorain"))):
        assert await provider.verify_token("t") is not None


async def test_other_login_is_rejected(provider):
    with patch.object(GitHubProvider, "load_access_token", AsyncMock(return_value=_token("someone-else"))):
        assert await provider.verify_token("t") is None


async def test_invalid_token_stays_rejected(provider):
    with patch.object(GitHubProvider, "load_access_token", AsyncMock(return_value=None)):
        assert await provider.verify_token("t") is None


def test_empty_allowlist_refuses_to_start():
    with pytest.raises(ValueError):
        AllowlistGitHubProvider(
            allowed_logins=[" "],
            client_id="id",
            client_secret="secret",
            base_url="https://x.example",
        )
