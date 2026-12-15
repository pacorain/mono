"""Mail operations on one Stalwart account, shaped for the MCP tools."""

from __future__ import annotations

import os
from dataclasses import dataclass
from datetime import UTC, date, datetime
from email.utils import formataddr, getaddresses
from html.parser import HTMLParser
from typing import Any
from zoneinfo import ZoneInfo

from mail_bridge.jmap import JmapClient, JmapError

DEFAULT_TIMEZONE = "America/Indiana/Indianapolis"
MAX_RESULTS = 50
# Large enough for nearly any message; longer bodies are cut, and say so.
MAX_BODY_BYTES = 256_000

SUMMARY_PROPERTIES = [
    "id",
    "threadId",
    "mailboxIds",
    "keywords",
    "from",
    "to",
    "subject",
    "receivedAt",
    "preview",
    "hasAttachment",
]


@dataclass(frozen=True)
class MailSettings:
    jmap_url: str
    username: str
    password: str
    from_name: str
    from_address: str
    timezone: ZoneInfo

    @classmethod
    def from_env(cls) -> MailSettings:
        return cls(
            jmap_url=os.environ["JMAP_URL"],
            username=os.environ["JMAP_USERNAME"],
            password=os.environ["JMAP_PASSWORD"],
            from_name=os.environ.get("MAIL_FROM_NAME", ""),
            from_address=os.environ.get("MAIL_FROM_ADDRESS") or os.environ["JMAP_USERNAME"],
            timezone=ZoneInfo(os.environ.get("MAIL_TIMEZONE", DEFAULT_TIMEZONE)),
        )


def to_utc_date(value: str, tz: ZoneInfo) -> str:
    """An ISO 8601 date or datetime as a JMAP UTCDate.

    A bare date means midnight in ``tz``; a datetime without an offset is
    read in ``tz`` too.
    """
    value = value.strip()
    if len(value) == 10:
        d = date.fromisoformat(value)
        parsed = datetime(d.year, d.month, d.day, tzinfo=tz)
    else:
        parsed = datetime.fromisoformat(value)
        if parsed.tzinfo is None:
            parsed = parsed.replace(tzinfo=tz)
    return parsed.astimezone(UTC).strftime("%Y-%m-%dT%H:%M:%SZ")


def parse_addresses(values: list[str] | None) -> list[dict[str, str]]:
    """["Name <a@b>", "c@d"] -> JMAP EmailAddress objects."""
    result = []
    for name, address in getaddresses(values or []):
        if not address or "@" not in address:
            raise ValueError(f"Not an email address: {name or address!r}")
        result.append({"name": name, "email": address} if name else {"email": address})
    return result


def format_addresses(addresses: list[dict[str, Any]] | None) -> list[str]:
    return [formataddr((a.get("name") or "", a.get("email") or "")) for a in addresses or []]


class _TextExtractor(HTMLParser):
    """Rough HTML to text: drops scripts and styles, keeps line breaks and links."""

    _BREAKS = {"br", "p", "div", "tr", "li", "h1", "h2", "h3", "h4", "h5", "h6", "blockquote"}

    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.parts: list[str] = []
        self._skip = 0
        self._href: str | None = None

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag in ("script", "style", "head"):
            self._skip += 1
        elif tag in self._BREAKS:
            self.parts.append("\n")
        elif tag == "a":
            self._href = dict(attrs).get("href")

    def handle_endtag(self, tag: str) -> None:
        if tag in ("script", "style", "head"):
            self._skip = max(0, self._skip - 1)
        elif tag in ("p", "div", "tr", "blockquote") or tag.startswith("h"):
            self.parts.append("\n")
        elif tag == "a" and self._href:
            if self._href.startswith(("http://", "https://")):
                self.parts.append(f" ({self._href})")
            self._href = None

    def handle_data(self, data: str) -> None:
        if not self._skip:
            self.parts.append(data)


def html_to_text(html: str) -> str:
    parser = _TextExtractor()
    parser.feed(html)
    parser.close()
    lines = [" ".join(line.split()) for line in "".join(parser.parts).splitlines()]
    text = "\n".join(lines)
    while "\n\n\n" in text:
        text = text.replace("\n\n\n", "\n\n")
    return text.strip()


class Mail:
    def __init__(self, client: JmapClient, settings: MailSettings) -> None:
        self._client = client
        self._settings = settings

    @property
    def timezone(self) -> ZoneInfo:
        return self._settings.timezone

    async def _mailboxes(self) -> list[dict[str, Any]]:
        (result,) = await self._client.call(
            (
                "Mailbox/get",
                {"ids": None, "properties": ["id", "name", "parentId", "role", "totalEmails", "unreadEmails"]},
            )
        )
        return result["list"]

    @staticmethod
    def _paths(mailboxes: list[dict[str, Any]]) -> dict[str, str]:
        by_id = {m["id"]: m for m in mailboxes}

        def path(m: dict[str, Any]) -> str:
            parent = by_id.get(m.get("parentId") or "")
            return f"{path(parent)}/{m['name']}" if parent else m["name"]

        return {m["id"]: path(m) for m in mailboxes}

    async def list_mailboxes(self) -> list[dict[str, Any]]:
        mailboxes = await self._mailboxes()
        paths = self._paths(mailboxes)
        return sorted(
            (
                {
                    "id": m["id"],
                    "name": paths[m["id"]],
                    "role": m.get("role"),
                    "total": m.get("totalEmails", 0),
                    "unread": m.get("unreadEmails", 0),
                }
                for m in mailboxes
            ),
            key=lambda m: (m["role"] != "inbox", m["role"] is None, m["name"].lower()),
        )

    def _summary(self, email: dict[str, Any], paths: dict[str, str]) -> dict[str, Any]:
        keywords = email.get("keywords") or {}
        return {
            "id": email["id"],
            "thread_id": email.get("threadId"),
            "mailboxes": [paths.get(i, i) for i in email.get("mailboxIds") or {}],
            "from": format_addresses(email.get("from")),
            "to": format_addresses(email.get("to")),
            "subject": email.get("subject"),
            "received_at": email.get("receivedAt"),
            "preview": email.get("preview"),
            "unread": "$seen" not in keywords,
            "flagged": "$flagged" in keywords,
            "has_attachment": bool(email.get("hasAttachment")),
        }

    async def search(
        self,
        *,
        text: str | None = None,
        from_: str | None = None,
        to: str | None = None,
        subject: str | None = None,
        mailbox_id: str | None = None,
        after: str | None = None,
        before: str | None = None,
        unread_only: bool = False,
        flagged_only: bool = False,
        has_attachment: bool | None = None,
        limit: int = 20,
        position: int = 0,
    ) -> dict[str, Any]:
        tz = self._settings.timezone
        conditions: list[dict[str, Any]] = []
        for key, value in (("text", text), ("from", from_), ("to", to), ("subject", subject)):
            if value:
                conditions.append({key: value})
        if mailbox_id:
            conditions.append({"inMailbox": mailbox_id})
        if after:
            conditions.append({"after": to_utc_date(after, tz)})
        if before:
            conditions.append({"before": to_utc_date(before, tz)})
        if unread_only:
            conditions.append({"notKeyword": "$seen"})
        if flagged_only:
            conditions.append({"hasKeyword": "$flagged"})
        if has_attachment is not None:
            conditions.append({"hasAttachment": has_attachment})
        query: dict[str, Any] = {
            "sort": [{"property": "receivedAt", "isAscending": False}],
            "position": max(0, position),
            "limit": max(1, min(limit, MAX_RESULTS)),
            "calculateTotal": True,
        }
        if conditions:
            query["filter"] = conditions[0] if len(conditions) == 1 else {"operator": "AND", "conditions": conditions}

        mailboxes = await self._mailboxes()
        found, got = await self._client.call(
            ("Email/query", query),
            (
                "Email/get",
                {
                    "#ids": {"resultOf": "0", "name": "Email/query", "path": "/ids"},
                    "properties": SUMMARY_PROPERTIES,
                },
            ),
        )
        paths = self._paths(mailboxes)
        return {
            "total": found.get("total"),
            "position": found.get("position", 0),
            "emails": [self._summary(e, paths) for e in got["list"]],
        }

    async def get_email(self, email_id: str, max_chars: int = 20_000) -> dict[str, Any]:
        mailboxes = await self._mailboxes()
        (got,) = await self._client.call(
            (
                "Email/get",
                {
                    "ids": [email_id],
                    "properties": [
                        *SUMMARY_PROPERTIES,
                        "cc",
                        "replyTo",
                        "sentAt",
                        "messageId",
                        "textBody",
                        "bodyValues",
                        "attachments",
                    ],
                    "fetchTextBodyValues": True,
                    "maxBodyValueBytes": MAX_BODY_BYTES,
                },
            )
        )
        if not got["list"]:
            raise JmapError(f"No email with id {email_id!r}")
        email = got["list"][0]
        values = email.get("bodyValues") or {}
        parts = []
        truncated = False
        for part in email.get("textBody") or []:
            value = values.get(part.get("partId"), {})
            truncated = truncated or bool(value.get("isTruncated"))
            body = value.get("value", "")
            parts.append(html_to_text(body) if part.get("type") == "text/html" else body.strip())
        body = "\n\n".join(p for p in parts if p)
        if len(body) > max_chars:
            body, truncated = body[:max_chars], True

        result = self._summary(email, self._paths(mailboxes))
        result.update(
            {
                "cc": format_addresses(email.get("cc")),
                "reply_to": format_addresses(email.get("replyTo")),
                "sent_at": email.get("sentAt"),
                "message_id": (email.get("messageId") or [None])[0],
                "body": body,
                "body_truncated": truncated,
                "attachments": [
                    {"name": a.get("name"), "type": a.get("type"), "size": a.get("size")}
                    for a in email.get("attachments") or []
                ],
            }
        )
        return result

    async def get_thread(self, thread_id: str) -> list[dict[str, Any]]:
        mailboxes = await self._mailboxes()
        _, got = await self._client.call(
            ("Thread/get", {"ids": [thread_id]}),
            (
                "Email/get",
                {
                    "#ids": {"resultOf": "0", "name": "Thread/get", "path": "/list/*/emailIds"},
                    "properties": SUMMARY_PROPERTIES,
                },
            ),
        )
        paths = self._paths(mailboxes)
        emails = [self._summary(e, paths) for e in got["list"]]
        return sorted(emails, key=lambda e: e["received_at"] or "")

    async def _set(self, update: dict[str, dict[str, Any]]) -> dict[str, Any]:
        (result,) = await self._client.call(("Email/set", {"update": update}))
        failed = {
            email_id: (err.get("description") or err.get("type"))
            for email_id, err in (result.get("notUpdated") or {}).items()
        }
        return {"updated": sorted((result.get("updated") or {}).keys()), "failed": failed}

    async def move(self, email_ids: list[str], mailbox_id: str) -> dict[str, Any]:
        """Put each email in exactly one mailbox."""
        if not email_ids:
            raise ValueError("Give at least one email id")
        known = {m["id"]: m for m in await self._mailboxes()}
        if mailbox_id not in known:
            raise ValueError(f"No mailbox with id {mailbox_id!r}; call list_mailboxes")
        return await self._set({i: {"mailboxIds": {mailbox_id: True}} for i in email_ids})

    async def set_flags(
        self, email_ids: list[str], *, read: bool | None = None, flagged: bool | None = None
    ) -> dict[str, Any]:
        if not email_ids:
            raise ValueError("Give at least one email id")
        patch: dict[str, Any] = {}
        if read is not None:
            patch["keywords/$seen"] = True if read else None
        if flagged is not None:
            patch["keywords/$flagged"] = True if flagged else None
        if not patch:
            raise ValueError("Set read, flagged or both")
        return await self._set({i: dict(patch) for i in email_ids})

    async def create_draft(
        self,
        *,
        to: list[str],
        subject: str | None,
        body: str,
        cc: list[str] | None = None,
        reply_to_email_id: str | None = None,
    ) -> dict[str, Any]:
        mailboxes = await self._mailboxes()
        drafts = next((m for m in mailboxes if m.get("role") == "drafts"), None)
        if drafts is None:
            raise JmapError("This account has no Drafts mailbox")

        email: dict[str, Any] = {
            "mailboxIds": {drafts["id"]: True},
            "keywords": {"$draft": True, "$seen": True},
            "from": [
                {"name": self._settings.from_name, "email": self._settings.from_address}
                if self._settings.from_name
                else {"email": self._settings.from_address}
            ],
            "to": parse_addresses(to),
            "textBody": [{"partId": "body", "type": "text/plain"}],
            "bodyValues": {"body": {"value": body}},
        }
        if cc:
            email["cc"] = parse_addresses(cc)

        if reply_to_email_id:
            (got,) = await self._client.call(
                (
                    "Email/get",
                    {"ids": [reply_to_email_id], "properties": ["messageId", "references", "subject"]},
                )
            )
            if not got["list"]:
                raise JmapError(f"No email with id {reply_to_email_id!r}")
            original = got["list"][0]
            message_ids = original.get("messageId") or []
            if message_ids:
                email["inReplyTo"] = message_ids[:1]
                email["references"] = [*(original.get("references") or []), message_ids[0]]
            if not subject:
                old = original.get("subject") or ""
                subject = old if old.lower().startswith("re:") else f"Re: {old}".strip()
        email["subject"] = subject or ""

        (result,) = await self._client.call(("Email/set", {"create": {"draft": email}}))
        created = (result.get("created") or {}).get("draft")
        if not created:
            err = (result.get("notCreated") or {}).get("draft", {})
            raise JmapError(f"Stalwart didn't save the draft: {err.get('description') or err.get('type')}")
        return {"id": created["id"], "thread_id": created.get("threadId"), "mailbox": drafts["name"]}
