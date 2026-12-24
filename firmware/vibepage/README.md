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
radio, but LilyGoLib won't compile without knowing which one is fitted.

## Secrets

Nothing secret is in this repo. `src/secrets.h` (wifi + broker credentials) are gitignored and rendered from
their `.tpl` counterparts with `op inject`. 

```bash
op inject -i src/secrets.h.tpl -o src/secrets.h
```

## Using it

| Control | Action |
| --- | --- |
| Encoder rotate / arrow keys | Move focus between footer buttons |
| Encoder press / `ENTER` | Activate focused button |
| **ACK** | Acknowledge the page, stop the nagging, publish the ack |
| Volume −/＋ | Adjust volume in steps of 10 |
| Mute | Toggle silent mode |

Volume and silent mode persist across reboots and can also be set remotely by
publishing to the config topic — so Home Assistant can silence the pager
overnight and restore it in the morning.

Silent mode mutes **sound only**; haptics still fire. A silent pager that
doesn't buzz isn't a pager.

An unacknowledged page re-alerts every 30s (`REALERT_INTERVAL_MS`) for up to 30
minutes (`REALERT_TIMEOUT_MS`), then goes quiet but stays on screen.

## Known limitations

- PubSubClient publishes at QoS 0 only, so the ack is fire-and-forget. It is
  sent only if the broker is connected at the time; there is no offline queue.
- Inbound messages larger than `MQTT_BUFFER_SIZE` (4 KB) are dropped by
  PubSubClient *silently*. Bodies are truncated to `PAGE_BODY_MAX` for display.
- `lvgl`, `RadioLib`, `XPowersLib` and `SensorLib` versions are left to
  `LilyGoLib/library.json` rather than pinned here; pinning different versions
  installs a second copy of each alongside. `platformio.ini` lists only the
  dependencies LilyGoLib needs but fails to declare.
- The build is verified to compile only. It has not been run on hardware.

## Behaviour on reboot with an outstanding page

If the device restarts while a page is still unacknowledged, the retained
message brings it straight back onto the screen, still red and still
acknowledgeable — but **silently**. That is deliberate: the same NVS marker
that stops reconnects from re-alerting can't distinguish "reconnected" from
"rebooted". Given the alternative is a boot loop that screams every cycle,
quiet-but-visible is the safer default. Acknowledging still publishes normally.
