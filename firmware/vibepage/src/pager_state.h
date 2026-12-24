#pragma once

#include <Arduino.h>
#include "config.h"

// A single page, as parsed out of the MQTT payload.
struct PageItem {
    bool     valid   = false;
    bool     acked   = false;
    uint32_t hash    = 0;                    // raw payload hash: dedup key AND ack id
    char     id[9]   = {0};                 // 8 hex chars of the payload hash
    char     subject[PAGE_SUBJECT_MAX] = {0};
    char     body[PAGE_BODY_MAX]       = {0};
    uint32_t received_ms = 0;
};

// FNV-1a over the raw payload. This value does double duty: it is both the
// de-duplication key and the correlation id we echo back in the ack, so Home
// Assistant can tell *which* page was acknowledged. The automation's payload
// carries no incident id of its own, so a content hash is all we have.
uint32_t page_hash(const uint8_t *data, size_t len);

// Split "subject\nbody..." into a PageItem and stamp it with `hash`.
void page_parse(PageItem &out, uint32_t hash, const uint8_t *payload, size_t len);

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
//
// Returns true if `hash` differs from the last page we alerted on, i.e. this
// is genuinely new and deserves noise.
bool is_new_page(uint32_t hash);
void mark_alerted(uint32_t hash);

// Remember that a given page was acked, so a retained replay after reboot
// comes back already-acknowledged instead of nagging again.
void     mark_acked(uint32_t hash);
uint32_t acked_hash();

// --- Deferred acks --------------------------------------------------------
//
// Acking while the broker is unreachable must not silently evaporate: the UI
// has already told the user the page is handled. The pending ack is persisted
// so it survives a reboot and is flushed on the next successful connect.
void        set_pending_ack(uint32_t hash, const char *subject);
void        clear_pending_ack();
bool        has_pending_ack();
uint32_t    pending_ack_hash();
const char *pending_ack_subject();

} // namespace settings
