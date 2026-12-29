"""Read-only check that the app password works: lists mailboxes and the newest emails.

Run from app/ with JMAP_URL, JMAP_USERNAME and JMAP_PASSWORD set (see ../README.md).
"""

from __future__ import annotations

import asyncio

from mail_bridge.jmap import JmapClient
from mail_bridge.mail import Mail, MailSettings


async def run() -> None:
    settings = MailSettings.from_env()
    client = JmapClient(settings.jmap_url, settings.username, settings.password)
    try:
        mail = Mail(client, settings)
        for box in await mail.list_mailboxes():
            print(f"{box['name']:<30} {box['role'] or '':<8} {box['unread']:>5} unread / {box['total']}")
        newest = await mail.search(limit=3)
        print(f"\n{newest['total']} emails in all. Newest:")
        for email in newest["emails"]:
            print(f"  {email['received_at']}  {', '.join(email['from'])}: {email['subject']}")
    finally:
        await client.aclose()


if __name__ == "__main__":
    asyncio.run(run())
