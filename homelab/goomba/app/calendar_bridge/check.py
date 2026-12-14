"""Step 1: prove CalDAV works before any MCP or OAuth is involved.

Lists your iCloud calendars and how many events each has in the next 7 days.

    ICLOUD_APPLE_ID=you@icloud.com \\
    ICLOUD_APP_PASSWORD="$(op read op://<vault>/calendar-bridge-icloud/password)" \\
    uv run python -m calendar_bridge.check

Read-only: it never writes to your calendar.
"""

from __future__ import annotations

from datetime import datetime, timedelta

from calendar_bridge.icloud import ICloudCalendar, ICloudSettings


def main() -> None:
    calendar = ICloudCalendar(ICloudSettings.from_env())
    calendars = calendar.list_calendars()
    print(f"Found {len(calendars)} event calendars:")
    now = datetime.now(calendar.timezone)
    for cal in calendars:
        events = calendar.list_events(now, now + timedelta(days=7), [cal["id"]])
        print(f"  {cal['name']} ({cal['id']}): {len(events)} events in the next 7 days")


if __name__ == "__main__":
    main()
