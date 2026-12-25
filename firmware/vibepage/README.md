# vibepage

A PagerDuty pager for the [LilyGO T-LoRa-Pager](https://www.lilygo.cc/products/t-lora-pager).

Home Assistant watches the mailbox PagerDuty notifies, publishes the alert to
MQTT, and this firmware turns it into something that will actually wake you up:
it beeps, it buzzes, it keeps nagging until you acknowledge, and it publishes
an ack back to the broker so the rest of your automation knows you're on it.

## How it fits together

```
PagerDuty ──email──> IMAP ──> Home Assistant ──publish──> MQTT broker
                                                            │  home/notification/pagerduty/alert  (retained)
                                                            ▼
                                                        T-LoRa-Pager
                                                            │  home/notification/pagerduty/ack
                                                            ▼
                                                       your automations
```

### Topics

| Topic | Direction | Payload |
| --- | --- | --- |
| `home/notification/pagerduty/alert` | in | Plain text. First line = subject, rest = body. Published **retained** by `automation.yaml`. |
| `home/notification/pagerduty/ack` | out | `{"id","subject","acked_by","uptime_ms"}` |
| `home/notification/pagerduty/config` | in | `{"silent":true,"volume":60}` — either key optional |
| `home/notification/pagerduty/status` | out | `online` / `offline` (retained last-will) |

## Two design details worth knowing

**The retained-message trap.** Your automation publishes with `retain: true`, so
the broker replays the last page every time the pager reconnects, reboots, or
the broker restarts. Left alone, that means the device screams at you every
time it powers on. vibepage hashes each payload (FNV-1a) and keeps the marker
in NVS — *not* just in RAM, since a RAM-only marker would still re-alert on
every power cycle, which is exactly when you pick the device up. A replayed
page is rendered on screen silently; only a genuinely new hash makes noise.

Consequence to be aware of: two *byte-identical* pages are treated as one. The
automation payload carries no incident id, so a content hash is the only
correlation key available. If you want to fix that properly, add something
unique to the payload in Home Assistant (see below).

**Correlating the ack.** For the same reason, the ack echoes the payload hash
as `id`. One value does both jobs — dedup key and correlation id — so an
automation consuming the ack can match it to the page that caused it.

### Recommended: give your pages a real ID

Because the only correlation key is a content hash, a page whose text exactly
repeats an earlier one is treated as the same page. If the earlier one was
acknowledged, the repeat is shown **already green and marked ACKNOWLEDGED** and
never alerts — the display would be actively wrong, not merely quiet. Adding a
timestamp to the payload makes every page unique and removes the whole class of
problem, so do this unless you have a reason not to:

```yaml
payload: |-
  {{ event.data.subject }}
  {{ event.data.text }}
  <!-- {{ now().isoformat() }} -->
```

## Build and flash

Requires **PlatformIO Core ≥ 6.1.19** (`pio upgrade`, or
`pip install -U platformio`) — the pioarduino platform below refuses to load on
older cores.

The stock `espressif32` platform is pinned to arduino-esp32 2.0.17 (ESP-IDF
4.4), which cannot build LilyGoLib at all: its display code uses `esp_lcd`
fields (`rgb_ele_order`, `data_endian`) that only exist in IDF 5. So
`platformio.ini` pulls the
[pioarduino](https://github.com/pioarduino/platform-espressif32) fork, which
ships arduino-esp32 3.3.11 and supplies the `lilygo_tlora_pager` board variant
LilyGoLib needs for its pin macros. `boards/tlora_pager.json` is a local board
definition mirroring the `LilyGo-T-LoRa-Pager` entry from that core's
`boards.txt`.

> Note: LilyGo's own [LilyGoLib-PlatformIO](https://github.com/Xinyuan-LilyGO/LilyGoLib-PlatformIO)
> repo pins `espressif32@6.10.0` and vendors a board variant. That combination
> is stale — it cannot compile current LilyGoLib master, for the IDF 5 reason
> above.

```bash
git submodule update --init --recursive
op inject -i src/secrets.h.tpl -o src/secrets.h
pio run -t upload && pio device monitor
```

See [Secrets](#secrets) below for the 1Password items that fills in.

**Check your radio module.** `platformio.ini` defines
`-DARDUINO_LILYGO_LORA_SX1262`. If your board has a different RF module, change
it to `_SX1280`, `_CC1101`, `_LR1121` or `_SI4432`. vibepage never uses the
radio yet (its power rail is switched off at boot), but LilyGoLib won't
compile without knowing which one is fitted.

## Tests

The pure logic (payload parsing, the FNV-1a hash, the "is this page new?"
decision, and the rules for who gets the screen) builds and runs on your
computer, no board needed:

```bash
pio test -e native
```

## How the firmware is laid out

| Task | Core | Job |
| --- | --- | --- |
| `loop()` (UI task) | 1 | The only code that touches LVGL or the screen. Blocks on the event queue between LVGL passes. |
| `net` | 0 | Owns WiFi and the MQTT client. A slow broker connect stalls only this task. |
| `alert` | 1 | Sound and haptics, which block for the length of a pattern. |

Background services post small events (`events.h`) to the UI task; the UI task
sends acks and the shutdown request back to `net` through its own command
queue. Nothing but the UI task calls LVGL, and nothing but `net` calls WiFi or
PubSubClient. Later apps (MeshCore, the pomodoro timer, Home) join as more
services on the same event queue.

| File | What it holds |
| --- | --- |
| `page.*` | Page parsing, hashing, the new/replay/acked decision (host-testable) |
| `settings.*` | NVS-backed settings and dedup markers, behind one mutex |
| `events.*` | The service-to-UI event queue |
| `net.*` | WiFi + MQTT service task |
| `alert.*` | Tones and haptics task, re-alert timer |
| `power.*` | Power rails, CPU clock, optional light sleep |
| `router.*` | Who gets the screen: takeover vs banner, return stack, banner queue (host-testable) |
| `shell.*` | Home screen, app switching, command layer, banners |
| `statusbar.*` | The status strip on LVGL's top layer |
| `app.h`, `app_*.cpp` | One class per app; each owns a screen and focus group |

## Power

LilyGoLib's `begin()` switches on every peripheral rail. vibepage skips the
drivers it doesn't use (GPS, NFC, motion sensor, SD card, USB mass storage,
LoRa radio) and `power::begin()` cuts their rails. The speaker amplifier and
the audio codec are powered only while a tone plays.

With the screen off:

- the CPU drops from 160 MHz to 80 MHz (the lowest WiFi allows);
- LVGL stops redrawing and polls the keyboard every 100 ms instead of ~33 ms;
- LilyGoLib's encoder task, which otherwise polls every 2 ms, is parked. The
  screen wakes on a key or a **press** of the wheel; turning it alone doesn't.

WiFi uses modem sleep between DTIM beacons, and pages are still pushed: the
net task reads the socket at least every 100 ms (`NET_POLL_MS`).

**Automatic light sleep** needs ESP-IDF power management and tickless idle,
which the stock arduino-esp32 libraries are built without. `power.cpp` already
uses them when the build has them (DFS between 40 and 160 MHz, light sleep
while on battery, held off on USB so the serial console keeps working). To try
it, rebuild the framework with pioarduino's `custom_sdkconfig` (slow on the
first build):

```ini
custom_sdkconfig =
    CONFIG_PM_ENABLE=y
    CONFIG_FREERTOS_USE_TICKLESS_IDLE=y
```

That path compiles, but hasn't been built as a full firmware or run.

## Secrets

Nothing secret is in this repo. `src/secrets.h` (wifi + broker credentials) are gitignored and rendered from
their `.tpl` counterparts with `op inject`. 

```bash
op inject -i src/secrets.h.tpl -o src/secrets.h
```

## Using it

The pager boots to a **home screen** with a tile for each app: Pager, Mesh,
Timer and Home. Turn the wheel (or use the arrow keys) to pick one and press
the wheel (or `ENTER`) to open it. A tile turns red when its app needs you,
such as an unacked page.

**Hold the wheel down** anywhere to open the command layer:

| Key | Action |
| --- | --- |
| `P` / `M` / `T` / `H` | Jump to Pager / Mesh / Timer / Home |
| `Space` | Back to the home screen |
| `ENTER` | Open the newest banner's app |
| `Backspace` | Dismiss the newest banner |
| `O`, then `ENTER` | Power off (on battery; on USB it says to unplug first) |
| Wheel press, any other key | Close |

The keyboard has no Alt key, and orange+letter already types digits and
symbols, so the command layer hangs off the wheel, which never types.

**Who gets the screen:**

- A page always takes over and alarms. Whatever you were doing stays as it
  was, a half-typed message included, and comes back about 1.5 s after you
  ack. While a page waits unacked behind another app, the status bar shows a
  red **PAGE**.
- The end of a pomodoro takes over too, unless a page is unacked; then it waits
  as a banner.
- Everything else (mesh DMs, smart home notices) slides in as a banner under
  the status bar for a few seconds. A short wheel press while it shows opens
  its app; afterwards the command layer can still open or dismiss it.

The rules live in `router.*` and are unit-tested (`pio test -e native`).

On the Pager screen:

| Control | Action |
| --- | --- |
| **ACK** | Acknowledge the page, stop the nagging, publish the ack |
| Volume −/＋ | Adjust volume in steps of 10 |
| Mute | Toggle silent mode |
| ⏻ | Screen off |
| Any key / wheel press (screen off) | Wake the screen |

Mesh, Timer and Home are placeholders until stages 5, 3 and 4. Mesh has a
compose box so you can try the page-over-draft rule now. Building with
`-D VIBEPAGE_DEMO_NOTICES` adds two command-layer keys for testing: `D` fakes a
mesh DM banner and `E` fakes a timer end.

Volume and silent mode persist across reboots and can also be set remotely by
publishing to the config topic — so Home Assistant can silence the pager
overnight and restore it in the morning.

Silent mode mutes **sound only**; haptics still fire. A silent pager that
doesn't buzz isn't a pager.

An unacknowledged page re-alerts every 30s (`REALERT_INTERVAL_MS`) for up to 30
minutes (`REALERT_TIMEOUT_MS`), then goes quiet but stays on screen.

## Known limitations

- PubSubClient publishes at QoS 0 only. An ack is persisted in NVS first and
  re-sent on the next connect if the broker was down, but once published it
  is fire-and-forget.
- Inbound messages larger than `MQTT_BUFFER_SIZE` (4 KB) are dropped by
  PubSubClient *silently*. Bodies are truncated to `PAGE_BODY_MAX` for display.
- Library versions LilyGoLib declares (lvgl, RadioLib, SensorLib, the NFC
  stack and friends) are left to `LilyGoLib/library.json` rather than pinned
  here; pinning different versions installs a second copy of each alongside.
  `platformio.ini` lists only what LilyGoLib needs but fails to declare.
- The build is verified to compile only. It has not been run on hardware.

## Behaviour on reboot with an outstanding page

If the device restarts while a page is still unacknowledged, the retained
message brings it straight back onto the screen, still red and still
acknowledgeable — but **silently**. That is deliberate: the same NVS marker
that stops reconnects from re-alerting can't distinguish "reconnected" from
"rebooted". Given the alternative is a boot loop that screams every cycle,
quiet-but-visible is the safer default. Acknowledging still publishes normally.
