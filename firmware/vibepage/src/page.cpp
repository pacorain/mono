#include "page.h"

#include <stdio.h>
#include <string.h>

uint32_t page_hash(const uint8_t *data, size_t len)
{
    uint32_t h = 2166136261UL; // FNV-1a offset basis
    for (size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 16777619UL;       // FNV prime
    }
    return h;
}

// Trim trailing CR/LF and spaces in place.
static void rstrip(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) {
        s[--n] = '\0';
    }
}

static size_t min_size(size_t a, size_t b) { return a < b ? a : b; }

void page_parse(PageItem &out, uint32_t hash, const uint8_t *payload, size_t len,
                uint32_t now_ms)
{
    out = PageItem();
    out.valid = true;
    out.hash = hash;
    out.received_ms = now_ms;
    snprintf(out.id, sizeof(out.id), "%08lx", (unsigned long)hash);

    // First line is the PagerDuty subject, the rest is the mail body.
    size_t split = len;
    for (size_t i = 0; i < len; i++) {
        if (payload[i] == '\n') { split = i; break; }
    }

    size_t subj_len = min_size(split, sizeof(out.subject) - 1);
    memcpy(out.subject, payload, subj_len);
    out.subject[subj_len] = '\0';
    rstrip(out.subject);

    if (split < len) {
        const uint8_t *body = payload + split + 1;
        size_t body_len = min_size(len - split - 1, sizeof(out.body) - 1);
        memcpy(out.body, body, body_len);
        out.body[body_len] = '\0';
        rstrip(out.body);
    }

    if (out.subject[0] == '\0') {
        strncpy(out.subject, "(no subject)", sizeof(out.subject) - 1);
    }
}

PageClass page_classify(uint32_t hash, uint32_t last_alerted_hash, uint32_t acked_hash)
{
    PageClass c;
    c.already_acked = (hash == acked_hash);
    c.is_new        = (hash != last_alerted_hash) && !c.already_acked;
    return c;
}
