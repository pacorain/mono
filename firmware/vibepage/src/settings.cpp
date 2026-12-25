#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace settings {

static Preferences       prefs;
static SemaphoreHandle_t s_lock = nullptr;

// Plain scalars are read without the lock (a 32-bit read is atomic on the
// ESP32); every write and every NVS round trip takes it.
static volatile uint8_t  s_volume = 70;
static volatile bool     s_silent = false;
static volatile uint32_t s_last_alerted = 0;
static volatile uint32_t s_acked = 0;
static uint32_t          s_pending_ack = 0;
static String            s_pending_subject;

namespace {
struct Lock {
    Lock()  { xSemaphoreTakeRecursive(s_lock, portMAX_DELAY); }
    ~Lock() { xSemaphoreGiveRecursive(s_lock); }
};
} // namespace

void begin()
{
    if (!s_lock) s_lock = xSemaphoreCreateRecursiveMutex();
    Lock l;
    prefs.begin("vibepage", false);
    uint8_t v      = prefs.getUChar("vol", 70);
    s_volume       = v > 100 ? 100 : v;
    s_silent       = prefs.getBool("silent", false);
    s_last_alerted = prefs.getUInt("lasthash", 0);
    s_acked        = prefs.getUInt("ackhash", 0);
    s_pending_ack  = prefs.getUInt("pendack", 0);
    // Only read the subject when there is actually a pending ack -- Preferences
    // logs an error line for a missing key even when a default is supplied.
    s_pending_subject = s_pending_ack ? prefs.getString("pendsubj", "") : String();
}

uint8_t volume() { return s_volume; }

void set_volume(uint8_t v)
{
    if (v > 100) v = 100;
    Lock l;
    if (v == s_volume) return;
    s_volume = v;
    prefs.putUChar("vol", v);
}

bool silent() { return s_silent; }

void set_silent(bool s)
{
    Lock l;
    if (s == s_silent) return;
    s_silent = s;
    prefs.putBool("silent", s);
}

uint32_t last_alerted_hash() { return s_last_alerted; }

void mark_alerted(uint32_t hash)
{
    Lock l;
    if (hash == s_last_alerted) return;
    s_last_alerted = hash;
    prefs.putUInt("lasthash", hash);
}

void mark_acked(uint32_t hash)
{
    Lock l;
    if (hash == s_acked) return;
    s_acked = hash;
    prefs.putUInt("ackhash", hash);
}

uint32_t acked_hash() { return s_acked; }

void set_pending_ack(uint32_t hash, const char *subject)
{
    Lock l;
    s_pending_ack = hash;
    s_pending_subject = subject ? subject : "";
    prefs.putUInt("pendack", hash);
    prefs.putString("pendsubj", s_pending_subject);
}

void clear_pending_ack_if(uint32_t hash)
{
    Lock l;
    if (s_pending_ack == 0 || s_pending_ack != hash) return;
    s_pending_ack = 0;
    s_pending_subject = "";
    prefs.remove("pendack");
    prefs.remove("pendsubj");
}

bool pending_ack(uint32_t &hash, char *subject, size_t subject_len)
{
    Lock l;
    if (s_pending_ack == 0) return false;
    hash = s_pending_ack;
    if (subject && subject_len) {
        strncpy(subject, s_pending_subject.c_str(), subject_len - 1);
        subject[subject_len - 1] = '\0';
    }
    return true;
}

} // namespace settings
