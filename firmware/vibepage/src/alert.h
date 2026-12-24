#pragma once

#include <Arduino.h>

namespace alert {

// Spins up the audio codec, renders the tone buffers and starts the worker
// task. Must be called after instance.begin().
void begin();

// Fire the full page alert: beep pattern + haptic burst. Honours silent mode
// (haptics still fire when silent -- a silent pager should still buzz).
void page_alert();

// Short confirmation blip when a page is acknowledged.
void ack_blip();

// Short preview tone at the current volume, so a volume change is audible.
// No-op in silent mode -- there is nothing to preview.
void volume_beep();

// Called from loop(). Re-fires page_alert() every REALERT_INTERVAL_MS while a
// page is outstanding, until acknowledged or REALERT_TIMEOUT_MS elapses.
void tick();

void start_nagging();
void stop_nagging();
bool nagging();

} // namespace alert
