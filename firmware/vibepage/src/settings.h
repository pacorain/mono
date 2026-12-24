#pragma once

// Settings persisted in NVS. Called from more than one task (UI, net, alert),
// so every NVS access is serialised behind one mutex inside settings.cpp.

#include <stddef.h>
#include <stdint.h>

namespace settings {

void begin();

// --- Sound ---------------------------------------------------------------
uint8_t volume();                 // 0-100
void    set_volume(uint8_t v);
bool    silent();
void    set_silent(bool s);

// --- Retained-message de-duplication -------------------------------------
//
// The HA automation publishes with retain:true, so the broker re-delivers the
// last page on every reconnect, reboot and broker restart. An in-RAM "last
// seen" marker would still re-alert on every power cycle -- which is exactly
// when you pick the device up. So the marker lives in NVS.
uint32_t last_alerted_hash();
void     mark_alerted(uint32_t hash);

// Remember that a given page was acked, so a retained replay after reboot
// comes back already-acknowledged instead of nagging again.
void     mark_acked(uint32_t hash);
uint32_t acked_hash();

// --- Deferred acks --------------------------------------------------------
//
// Acking while the broker is unreachable must not silently evaporate: the UI
// has already told the user the page is handled. The pending ack is persisted
// so it survives a reboot and is flushed on the next successful connect.
void set_pending_ack(uint32_t hash, const char *subject);
// Clears the pending ack only if it is still `hash`, so a newer ack recorded
// while an older one was being published is never wiped by mistake.
void clear_pending_ack_if(uint32_t hash);
// Copies the pending ack out. Returns false when there is none.
bool pending_ack(uint32_t &hash, char *subject, size_t subject_len);

} // namespace settings
