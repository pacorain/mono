"""Read and add iCloud Calendar events over CalDAV.

iCloud only accepts Basic auth with an app-specific password (made at
account.apple.com), never the Apple ID's real password.
"""

from __future__ import annotations

import os
import threading
import uuid
from dataclasses import dataclass
from datetime import date, datetime, timedelta
from typing import Any
from zoneinfo import ZoneInfo

import caldav

ICLOUD_URL = "https://caldav.icloud.com/"
DEFAULT_TIMEZONE = "America/Indiana/Indianapolis"
MAX_DESCRIPTION_CHARS = 500


@dataclass(frozen=True)
class ICloudSettings:
    apple_id: str
    app_password: str
    timezone: ZoneInfo

    @classmethod
    def from_env(cls) -> ICloudSettings:
        return cls(
            apple_id=os.environ["ICLOUD_APPLE_ID"],
            app_password=os.environ["ICLOUD_APP_PASSWORD"],
            timezone=ZoneInfo(os.environ.get("CALENDAR_TIMEZONE", DEFAULT_TIMEZONE)),
        )


def parse_when(value: str, tz: ZoneInfo) -> date | datetime:
    """Parse an ISO 8601 date or datetime.

    A bare date ("2026-12-01") is an all-day value. A datetime without an
    offset is read in ``tz``.
    """
    value = value.strip()
    if len(value) == 10:
        return date.fromisoformat(value)
    parsed = datetime.fromisoformat(value)
    if parsed.tzinfo is None:
        parsed = parsed.replace(tzinfo=tz)
    return parsed


def _as_datetime(value: date | datetime, tz: ZoneInfo) -> datetime:
    if isinstance(value, datetime):
        return value if value.tzinfo else value.replace(tzinfo=tz)
    return datetime(value.year, value.month, value.day, tzinfo=tz)


def _format(value: date | datetime | None, tz: ZoneInfo) -> str | None:
    if value is None:
        return None
    if isinstance(value, datetime):
        if value.tzinfo is None:
            value = value.replace(tzinfo=tz)
        return value.astimezone(tz).isoformat()
    return value.isoformat()


def calendar_id(calendar: caldav.Calendar) -> str:
    """The last path segment of the calendar's URL, which iCloud keeps stable."""
    return str(calendar.url).rstrip("/").rsplit("/", 1)[-1]


class ICloudCalendar:
    """A small, thread-safe facade over one iCloud account."""

    def __init__(self, settings: ICloudSettings) -> None:
        self._settings = settings
        self._client = caldav.DAVClient(
            url=ICLOUD_URL,
            username=settings.apple_id,
            password=settings.app_password,
            features="icloud",
        )
        self._lock = threading.Lock()
        self._principal: caldav.Principal | None = None

    @property
    def timezone(self) -> ZoneInfo:
        return self._settings.timezone

    def _event_calendars(self) -> list[caldav.Calendar]:
        with self._lock:
            if self._principal is None:
                self._principal = self._client.principal()
            calendars = self._principal.calendars()
        # iCloud keeps Reminders lists next to calendars; keep event calendars only.
        result = []
        for cal in calendars:
            try:
                components = cal.get_supported_components()
            except Exception:  # noqa: BLE001 - be lenient with odd collections
                components = ["VEVENT"]
            if "VEVENT" in components:
                result.append(cal)
        return result

    def _find(self, cal_id: str) -> caldav.Calendar:
        for cal in self._event_calendars():
            if calendar_id(cal) == cal_id:
                return cal
        raise ValueError(f"No calendar with id {cal_id!r}. Call list_calendars first.")

    def list_calendars(self) -> list[dict[str, str]]:
        return [
            {"id": calendar_id(cal), "name": cal.get_display_name() or calendar_id(cal)}
            for cal in self._event_calendars()
        ]

    def list_events(
        self,
        start: date | datetime,
        end: date | datetime,
        calendar_ids: list[str] | None = None,
    ) -> list[dict[str, Any]]:
        tz = self._settings.timezone
        start_dt, end_dt = _as_datetime(start, tz), _as_datetime(end, tz)
        if end_dt <= start_dt:
            raise ValueError("end must be after start")

        calendars = self._event_calendars()
        if calendar_ids:
            wanted = set(calendar_ids)
            calendars = [c for c in calendars if calendar_id(c) in wanted]

        events: list[dict[str, Any]] = []
        for cal in calendars:
            name = cal.get_display_name() or calendar_id(cal)
            for found in cal.search(start=start_dt, end=end_dt, event=True, expand=True):
                events.append(_event_to_dict(found.icalendar_component, cal, name, tz))
        events.sort(key=lambda e: e["start"] or "")
        return events

    def create_event(
        self,
        cal_id: str,
        summary: str,
        start: date | datetime,
        end: date | datetime | None = None,
        location: str | None = None,
        description: str | None = None,
    ) -> dict[str, Any]:
        tz = self._settings.timezone
        if isinstance(start, datetime):
            end = end or start + timedelta(hours=1)
            if not isinstance(end, datetime):
                raise ValueError("start and end must both be dates or both be datetimes")
        else:
            # All-day: iCloud needs an exclusive end date, one day after the last day.
            end = end or start + timedelta(days=1)
            if isinstance(end, datetime):
                raise ValueError("start and end must both be dates or both be datetimes")
        if end <= start:
            raise ValueError("end must be after start")

        cal = self._find(cal_id)
        fields: dict[str, Any] = {
            "uid": str(uuid.uuid4()),
            "dtstart": start,
            "dtend": end,
            "summary": summary,
        }
        if location:
            fields["location"] = location
        if description:
            fields["description"] = description
        created = cal.add_event(**fields)
        return _event_to_dict(
            created.icalendar_component, cal, cal.get_display_name() or cal_id, tz
        )


def _event_to_dict(component: Any, cal: caldav.Calendar, cal_name: str, tz: ZoneInfo) -> dict[str, Any]:
    def text(key: str) -> str | None:
        value = component.get(key)
        return str(value) if value is not None else None

    start = component.get("dtstart")
    end = component.get("dtend")
    start_value = start.dt if start is not None else None
    end_value = end.dt if end is not None else None
    description = text("description")
    if description and len(description) > MAX_DESCRIPTION_CHARS:
        description = description[:MAX_DESCRIPTION_CHARS] + "…"
    return {
        "uid": text("uid"),
        "calendar_id": calendar_id(cal),
        "calendar": cal_name,
        "summary": text("summary") or "(no title)",
        "start": _format(start_value, tz),
        "end": _format(end_value, tz),
        "all_day": start_value is not None and not isinstance(start_value, datetime),
        "location": text("location"),
        "description": description,
    }
