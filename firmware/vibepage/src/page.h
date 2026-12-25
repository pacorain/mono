#pragma once

// Pure page handling: parsing, hashing and the "is this new?" decision.
// Nothing in here touches Arduino, FreeRTOS or NVS, so it builds and runs in
// the native test environment (`pio test -e native`).

#include <stddef.h>
#include <stdint.h>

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

// Split "subject\nbody..." into a PageItem and stamp it with `hash` and
// `now_ms`. Over-long subjects and bodies are truncated, never overrun.
void page_parse(PageItem &out, uint32_t hash, const uint8_t *payload, size_t len,
                uint32_t now_ms);

// What to do with an incoming page, given what NVS remembers.
//   is_new        : make noise and start nagging.
//   already_acked : show it green, as acknowledged.
// A retained replay of the page we last alerted on is neither: shown, quiet.
struct PageClass {
    bool is_new;
    bool already_acked;
};
PageClass page_classify(uint32_t hash, uint32_t last_alerted_hash, uint32_t acked_hash);
