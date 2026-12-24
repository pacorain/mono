#include "pager_state.h"

#include <Preferences.h>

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

void page_parse(PageItem &out, uint32_t hash, const uint8_t *payload, size_t len)
{
    out = PageItem();
    out.valid = true;
    out.hash = hash;
    out.received_ms = millis();
    snprintf(out.id, sizeof(out.id), "%08x", hash);

    // First line is the PagerDuty subject, the rest is the mail body.
    size_t split = len;
    for (size_t i = 0; i < len; i++) {
        if (payload[i] == '\n') { split = i; break; }
    }

    size_t subj_len = min(split, (size_t)(sizeof(out.subject) - 1));
    memcpy(out.subject, payload, subj_len);
    out.subject[subj_len] = '\0';
    rstrip(out.subject);

    if (split < len) {
        const uint8_t *body = payload + split + 1;
        size_t body_len = min(len - split - 1, (size_t)(sizeof(out.body) - 1));
        memcpy(out.body, body, body_len);
        out.body[body_len] = '\0';
        rstrip(out.body);
    }

    if (out.subject[0] == '\0') {
        strncpy(out.subject, "(no subject)", sizeof(out.subject) - 1);
    }
}

namespace settings {

static Preferences prefs;
static uint8_t  s_volume = 70;
static bool     s_silent = false;
static uint32_t s_last_alerted = 0;
static uint32_t s_acked = 0;
static uint32_t s_pending_ack = 0;
static String   s_pending_subject;

void begin()
{
    prefs.begin("vibepage", false);
    s_volume       = prefs.getUChar("vol", 70);
    s_silent       = prefs.getBool("silent", false);
    s_last_alerted = prefs.getUInt("lasthash", 0);
    s_acked        = prefs.getUInt("ackhash", 0);
    s_pending_ack  = prefs.getUInt("pendack", 0);
    // Only read the subject when there is actually a pending ack -- Preferences
    // logs an error line for a missing key even when a default is supplied.
    s_pending_subject = s_pending_ack ? prefs.getString("pendsubj", "") : String();
    if (s_volume > 100) s_volume = 100;
}

uint8_t volume() { return s_volume; }

void set_volume(uint8_t v)
{
    if (v > 100) v = 100;
    if (v == s_volume) return;
    s_volume = v;
    prefs.putUChar("vol", v);
}

bool silent() { return s_silent; }

void set_silent(bool s)
{
    if (s == s_silent) return;
    s_silent = s;
    prefs.putBool("silent", s);
}

bool is_new_page(uint32_t hash)
{
    return hash != s_last_alerted;
}

void mark_alerted(uint32_t hash)
{
    if (hash == s_last_alerted) return;
    s_last_alerted = hash;
    prefs.putUInt("lasthash", hash);
}

void mark_acked(uint32_t hash)
{
    if (hash == s_acked) return;
    s_acked = hash;
    prefs.putUInt("ackhash", hash);
}

uint32_t acked_hash() { return s_acked; }

void set_pending_ack(uint32_t hash, const char *subject)
{
    s_pending_ack = hash;
    s_pending_subject = subject ? subject : "";
    prefs.putUInt("pendack", hash);
    prefs.putString("pendsubj", s_pending_subject);
}

void clear_pending_ack()
{
    if (s_pending_ack == 0 && s_pending_subject.isEmpty()) return;
    s_pending_ack = 0;
    s_pending_subject = "";
    prefs.remove("pendack");
    prefs.remove("pendsubj");
}

bool        has_pending_ack()      { return s_pending_ack != 0; }
uint32_t    pending_ack_hash()     { return s_pending_ack; }
const char *pending_ack_subject()  { return s_pending_subject.c_str(); }

} // namespace settings
