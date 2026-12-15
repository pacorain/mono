import base64
import json
from unittest.mock import AsyncMock, patch
from zoneinfo import ZoneInfo

import httpx
import pytest
from fastmcp import Client
from fastmcp.server.auth import AccessToken
from fastmcp.server.auth.providers.github import GitHubProvider

from mail_bridge.jmap import JmapClient, JmapError
from mail_bridge.mail import Mail, MailSettings, html_to_text, parse_addresses, to_utc_date
from mail_bridge.server import CLAUDE_REDIRECT_URIS, AllowlistGitHubProvider, build_server

TZ = ZoneInfo("America/Indiana/Indianapolis")
AUTH = "Basic " + base64.b64encode(b"austin@rwhq.net:app_secret").decode()


class FakeStalwart:
    """Just enough of a JMAP server for the bridge's calls."""

    def __init__(self) -> None:
        self.mailboxes = {
            "a": {"id": "a", "name": "Inbox", "parentId": None, "role": "inbox", "totalEmails": 2, "unreadEmails": 1},
            "b": {"id": "b", "name": "Archive", "parentId": None, "role": "archive", "totalEmails": 0, "unreadEmails": 0},
            "c": {"id": "c", "name": "Drafts", "parentId": None, "role": "drafts", "totalEmails": 0, "unreadEmails": 0},
            "d": {"id": "d", "name": "Receipts", "parentId": "b", "role": None, "totalEmails": 0, "unreadEmails": 0},
        }
        self.emails = {
            "e1": {
                "id": "e1",
                "threadId": "t1",
                "mailboxIds": {"a": True},
                "keywords": {"$seen": True},
                "from": [{"name": "Mari", "email": "mari@example.com"}],
                "to": [{"email": "austin@rwhq.net"}],
                "subject": "Dinner Sunday?",
                "receivedAt": "2026-12-13T18:00:00Z",
                "preview": "Are you free",
                "hasAttachment": False,
                "messageId": ["m1@example.com"],
                "references": None,
                "textBody": [{"partId": "1", "type": "text/plain"}],
                "bodyValues": {"1": {"value": "Are you free Sunday?\n", "isTruncated": False}},
                "attachments": [],
            },
            "e2": {
                "id": "e2",
                "threadId": "t2",
                "mailboxIds": {"a": True},
                "keywords": {},
                "from": [{"email": "news@example.org"}],
                "to": [{"email": "austin@rwhq.net"}],
                "subject": "Weekly news",
                "receivedAt": "2026-12-14T09:00:00Z",
                "preview": "Hello",
                "hasAttachment": True,
                "messageId": ["m2@example.org"],
                "textBody": [{"partId": "1", "type": "text/html"}],
                "bodyValues": {
                    "1": {
                        "value": "<html><head><style>p{}</style></head><body><p>Hello <b>there</b></p>"
                        '<p><a href="https://example.org/x">Read</a></p><script>x()</script></body></html>',
                        "isTruncated": False,
                    }
                },
                "attachments": [{"name": "issue.pdf", "type": "application/pdf", "size": 1200}],
            },
        }
        self.requests: list[dict] = []

    def handler(self, request: httpx.Request) -> httpx.Response:
        if request.headers.get("authorization") != AUTH:
            return httpx.Response(401)
        if request.method == "GET" and request.url.path == "/.well-known/jmap":
            return httpx.Response(307, headers={"location": "/jmap/session"})
        if request.method == "GET" and request.url.path == "/jmap/session":
            return httpx.Response(
                200,
                json={
                    "apiUrl": "https://mail.rwhq.net/jmap/",
                    "primaryAccounts": {"urn:ietf:params:jmap:mail": "acc"},
                },
            )
        assert request.method == "POST" and request.url.host == "parakarry.test", request.url
        body = json.loads(request.content)
        self.requests.append(body)
        responses, results = [], {}
        for name, args, call_id in body["methodCalls"]:
            assert args.pop("accountId") == "acc"
            for key in [k for k in args if k.startswith("#")]:
                ref = args.pop(key)
                args[key[1:]] = self._resolve(results[ref["resultOf"]], ref["path"])
            out = getattr(self, name.replace("/", "_"))(args)
            results[call_id] = out
            responses.append([name, out, call_id])
        return httpx.Response(200, json={"methodResponses": responses})

    @staticmethod
    def _resolve(result: dict, path: str) -> list:
        if path == "/ids":
            return result["ids"]
        if path == "/list/*/emailIds":
            return [i for item in result["list"] for i in item["emailIds"]]
        raise AssertionError(path)

    def Mailbox_get(self, args):
        return {"list": list(self.mailboxes.values())}

    def Email_query(self, args):
        emails = sorted(self.emails.values(), key=lambda e: e["receivedAt"], reverse=True)
        self.last_query = args
        ids = [e["id"] for e in emails][args["position"] : args["position"] + args["limit"]]
        return {"ids": ids, "total": len(emails), "position": args["position"]}

    def Email_get(self, args):
        props = args["properties"]
        found = [self.emails[i] for i in args["ids"] if i in self.emails]
        return {"list": [{k: e.get(k) for k in props} for e in found]}

    def Thread_get(self, args):
        return {"list": [{"id": t, "emailIds": [e["id"] for e in self.emails.values() if e["threadId"] == t]} for t in args["ids"]]}

    def Email_set(self, args):
        out = {}
        if "update" in args:
            updated, not_updated = {}, {}
            for email_id, patch in args["update"].items():
                if email_id not in self.emails:
                    not_updated[email_id] = {"type": "notFound"}
                    continue
                for key, value in patch.items():
                    if key.startswith("keywords/"):
                        kw = key.split("/", 1)[1]
                        if value is None:
                            self.emails[email_id]["keywords"].pop(kw, None)
                        else:
                            self.emails[email_id]["keywords"][kw] = value
                    else:
                        self.emails[email_id][key] = value
                updated[email_id] = None
            out.update(updated=updated, notUpdated=not_updated)
        if "create" in args:
            email = args["create"]["draft"]
            self.created = email
            out["created"] = {"draft": {"id": "new1", "threadId": "t1"}}
        return out


@pytest.fixture
def stalwart():
    return FakeStalwart()


@pytest.fixture
def mail(stalwart):
    client = JmapClient(
        "https://parakarry.test",
        "austin@rwhq.net",
        "app_secret",
        transport=httpx.MockTransport(stalwart.handler),
    )
    settings = MailSettings(
        jmap_url="https://parakarry.test",
        username="austin@rwhq.net",
        password="app_secret",
        from_name="Austin Rainwater",
        from_address="austin@rwhq.net",
        timezone=TZ,
    )
    return Mail(client, settings)


def test_dates_are_read_in_local_time():
    assert to_utc_date("2026-12-01", TZ) == "2026-12-01T05:00:00Z"
    assert to_utc_date("2026-12-01T09:30", TZ) == "2026-12-01T14:30:00Z"
    assert to_utc_date("2026-12-01T09:30:00+00:00", TZ) == "2026-12-01T09:30:00Z"


def test_parse_addresses():
    assert parse_addresses(["Mari <mari@example.com>", "a@b.c"]) == [
        {"name": "Mari", "email": "mari@example.com"},
        {"email": "a@b.c"},
    ]
    with pytest.raises(ValueError):
        parse_addresses(["not an address"])


def test_html_to_text_drops_scripts_and_keeps_links():
    text = html_to_text('<style>x</style><p>Hi <b>you</b></p><a href="https://a.b/c">here</a><script>y</script>')
    assert text == "Hi you\nhere (https://a.b/c)"


async def test_wrong_password_says_so(stalwart):
    client = JmapClient("https://parakarry.test", "austin@rwhq.net", "nope", transport=httpx.MockTransport(stalwart.handler))
    with pytest.raises(JmapError, match="app password"):
        await client.account_id()


async def test_list_mailboxes_inbox_first_with_paths(mail):
    boxes = await mail.list_mailboxes()
    assert [b["name"] for b in boxes] == ["Inbox", "Archive", "Drafts", "Archive/Receipts"]


async def test_search_builds_filter_and_summaries(mail, stalwart):
    result = await mail.search(from_="mari", after="2026-12-01", unread_only=True, limit=500)
    query = stalwart.last_query
    assert query["limit"] == 50
    assert query["filter"] == {
        "operator": "AND",
        "conditions": [{"from": "mari"}, {"after": "2026-12-01T05:00:00Z"}, {"notKeyword": "$seen"}],
    }
    assert result["total"] == 2
    first = result["emails"][0]
    assert first["id"] == "e2" and first["unread"] and first["mailboxes"] == ["Inbox"]
    assert result["emails"][1]["from"] == ["Mari <mari@example.com>"]


async def test_get_email_turns_html_into_text(mail):
    email = await mail.get_email("e2")
    assert email["body"] == "Hello there\n\nRead (https://example.org/x)"
    assert email["attachments"] == [{"name": "issue.pdf", "type": "application/pdf", "size": 1200}]
    assert email["message_id"] == "m2@example.org"


async def test_get_email_cuts_long_bodies(mail, stalwart):
    stalwart.emails["e1"]["bodyValues"]["1"]["value"] = "x" * 3000
    email = await mail.get_email("e1", max_chars=1000)
    assert len(email["body"]) == 1000 and email["body_truncated"]


async def test_get_thread(mail):
    assert [e["id"] for e in await mail.get_thread("t1")] == ["e1"]


async def test_move_puts_email_in_one_mailbox(mail, stalwart):
    result = await mail.move(["e1", "missing"], "b")
    assert result == {"updated": ["e1"], "failed": {"missing": "notFound"}}
    assert stalwart.emails["e1"]["mailboxIds"] == {"b": True}


async def test_move_to_unknown_mailbox_is_refused(mail):
    with pytest.raises(ValueError):
        await mail.move(["e1"], "zzz")


async def test_set_flags(mail, stalwart):
    await mail.set_flags(["e1", "e2"], read=False, flagged=True)
    assert stalwart.emails["e1"]["keywords"] == {"$flagged": True}
    assert stalwart.emails["e2"]["keywords"] == {"$flagged": True}


async def test_reply_draft_joins_the_thread(mail, stalwart):
    result = await mail.create_draft(to=["Mari <mari@example.com>"], subject=None, body="Yes!", reply_to_email_id="e1")
    assert result["mailbox"] == "Drafts"
    draft = stalwart.created
    assert draft["mailboxIds"] == {"c": True}
    assert draft["keywords"] == {"$draft": True, "$seen": True}
    assert draft["subject"] == "Re: Dinner Sunday?"
    assert draft["inReplyTo"] == ["m1@example.com"]
    assert draft["references"] == ["m1@example.com"]
    assert draft["from"] == [{"name": "Austin Rainwater", "email": "austin@rwhq.net"}]
    assert draft["bodyValues"] == {"body": {"value": "Yes!"}}


async def test_tools_through_mcp(mail):
    server = build_server(mail, auth=None)
    async with Client(server) as client:
        names = {tool.name for tool in await client.list_tools()}
        assert names == {
            "list_mailboxes",
            "search_emails",
            "get_email",
            "get_thread",
            "move_emails",
            "set_flags",
            "create_draft",
        }
        result = await client.call_tool("search_emails", {"subject": "news", "limit": 5})
        assert result.structured_content["emails"][0]["subject"] == "Weekly news"


@pytest.fixture
def provider(tmp_path, monkeypatch):
    monkeypatch.setenv("FASTMCP_HOME", str(tmp_path))
    return AllowlistGitHubProvider(
        allowed_logins=["PacoRain"],
        client_id="id",
        client_secret="secret",
        base_url="https://goombario.example",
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
