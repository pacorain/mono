#include "alert.h"

#include <LilyGoLib.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>

#include "config.h"
#include "power.h"
#include "settings.h"

namespace alert {

static const uint32_t SAMPLE_RATE = 22050;
static const uint8_t  BITS        = 16;
static const uint8_t  CHANNELS    = 1;

// DRV2605 waveform id 1 is "Strong Click - 100%": the ack tap.
static const uint8_t HAPTIC_ACK = 1;

// A page drives the motor directly (real-time playback) rather than with a
// library effect: the built-in buzz effects last ~100 ms each, too short to
// notice in a pocket. Three long pulses at full strength instead.
static const uint8_t  PAGE_PULSES      = 3;
static const uint32_t PAGE_PULSE_ON_MS = 400;
static const uint32_t PAGE_PULSE_OFF_MS = 200;
static const uint8_t  RTP_FULL         = 0x7F;   // signed RTP format: max drive

enum SoundId : uint8_t { SND_PAGE = 0, SND_ACK = 1, SND_VOL = 2 };

// A tone pattern is a list of steps; freq_hz == 0 means silence.
struct ToneStep { uint16_t freq_hz; uint16_t ms; };

static const ToneStep PATTERN_PAGE[] = {
    {2093, 120}, {0, 70}, {2093, 120}, {0, 70}, {2093, 120}, {0, 70},
};
// A short tick, not a tune: confirmation without a second alarm.
static const ToneStep PATTERN_ACK[] = {
    {3200, 8},
};
static const ToneStep PATTERN_VOL[] = {
    {1760, 90},
};

struct Rendered { int16_t *pcm = nullptr; size_t samples = 0; };
static Rendered s_page_tone;
static Rendered s_ack_tone;
static Rendered s_vol_tone;

static QueueHandle_t s_queue = nullptr;

// Amplifier power-up settle time and DMA drain time around each tone.
static const uint32_t AMP_SETTLE_MS = 5;
static const uint32_t AMP_TAIL_MS   = 60;

// Render a tone pattern to 16-bit mono PCM. Each tone gets a short
// attack/release ramp so the speaker doesn't click on every edge.
static Rendered render(const ToneStep *steps, size_t n)
{
    Rendered out;
    for (size_t i = 0; i < n; i++) {
        out.samples += (size_t)steps[i].ms * SAMPLE_RATE / 1000;
    }

    out.pcm = (int16_t *)malloc(out.samples * sizeof(int16_t));
    if (!out.pcm) {
        Serial.println("[alert] out of memory rendering tone");
        out.samples = 0;
        return out;
    }

    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        size_t len = (size_t)steps[i].ms * SAMPLE_RATE / 1000;
        // 5 ms ramps, or a quarter of the tone each way for very short ones.
        size_t ramp = SAMPLE_RATE / 200;
        if (ramp > len / 4) ramp = len / 4 ? len / 4 : 1;
        if (steps[i].freq_hz == 0) {
            memset(out.pcm + pos, 0, len * sizeof(int16_t));
            pos += len;
            continue;
        }
        double step = 2.0 * M_PI * steps[i].freq_hz / SAMPLE_RATE;
        for (size_t s = 0; s < len; s++) {
            double env = 1.0;
            if (s < ramp)             env = (double)s / ramp;
            else if (s + ramp > len)  env = (double)(len - s) / ramp;
            out.pcm[pos + s] = (int16_t)(sin(step * s) * env * 26000.0);
        }
        pos += len;
    }
    return out;
}

static void play(const Rendered &r)
{
    if (!r.pcm || r.samples == 0) return;

    // Open the codec and power the amplifier only for the length of the tone.
    // Left on, the amp draws current all day, and an open I2S channel holds a
    // power-management lock that keeps the chip out of light sleep.
    int rc = instance.codec.open(BITS, CHANNELS, SAMPLE_RATE);
    if (rc != 0) {
        Serial.printf("[alert] codec.open failed: %d\n", rc);
        return;
    }

    instance.powerControl(POWER_SPEAK, true);
    vTaskDelay(pdMS_TO_TICKS(AMP_SETTLE_MS));
    instance.codec.setVolume(settings::volume());
    rc = instance.codec.write((uint8_t *)r.pcm, r.samples * sizeof(int16_t));
    if (rc != 0) Serial.printf("[alert] codec.write failed: %d\n", rc);

    // write() returns once the last samples are queued for DMA; let them play
    // out before cutting the amp, or the tail of the tone is clipped.
    vTaskDelay(pdMS_TO_TICKS(AMP_TAIL_MS));
    instance.powerControl(POWER_SPEAK, false);
    instance.codec.close();
}

static void tap(uint8_t effect)
{
    instance.setHapticEffects(effect);
    instance.vibrator();
}

static void page_buzz()
{
    if (!(instance.getDeviceProbe() & HW_DRV_ONLINE)) return;
    for (uint8_t i = 0; i < PAGE_PULSES; i++) {
        instance.drv.setMode(HapticMode::REAL_TIME_PLAYBACK);
        instance.drv.setRealtimeValue(RTP_FULL);
        vTaskDelay(pdMS_TO_TICKS(PAGE_PULSE_ON_MS));
        instance.drv.setRealtimeValue(0);
        instance.drv.setMode(HapticMode::INTERNAL_TRIGGER);
        if (i + 1 < PAGE_PULSES) vTaskDelay(pdMS_TO_TICKS(PAGE_PULSE_OFF_MS));
    }
}

// Sound + haptics are blocking, so they run here rather than on the LVGL loop.
static void alert_task(void *)
{
    uint8_t id;
    for (;;) {
        if (xQueueReceive(s_queue, &id, portMAX_DELAY) != pdTRUE) continue;

        // Keep the chip out of light sleep while I2S and the haptic driver
        // are mid-pattern. A no-op on builds without power management.
        power::AwakeHold hold;

        if (id == SND_PAGE) {
            // A silenced pager still buzzes -- silent mode mutes sound only.
            page_buzz();
            if (!settings::silent() && settings::volume() > 0) play(s_page_tone);
        } else if (id == SND_ACK) {
            tap(HAPTIC_ACK);
            if (!settings::silent() && settings::volume() > 0) play(s_ack_tone);
        } else {
            // Volume preview: audio only, no haptic -- this is just "how loud is it".
            if (!settings::silent() && settings::volume() > 0) play(s_vol_tone);
        }
    }
}

void begin()
{
    if (s_queue) return;

    s_page_tone = render(PATTERN_PAGE, sizeof(PATTERN_PAGE) / sizeof(PATTERN_PAGE[0]));
    s_ack_tone  = render(PATTERN_ACK,  sizeof(PATTERN_ACK)  / sizeof(PATTERN_ACK[0]));
    s_vol_tone  = render(PATTERN_VOL,  sizeof(PATTERN_VOL)  / sizeof(PATTERN_VOL[0]));

    if (!(instance.getDeviceProbe() & HW_DRV_ONLINE)) {
        Serial.println("[alert] WARNING: haptic driver not found, pages will not vibrate");
    }

    s_queue = xQueueCreate(4, sizeof(uint8_t));
    xTaskCreatePinnedToCore(alert_task, "alert", 4096, nullptr, 3, nullptr, 1);
}

static void enqueue(SoundId id)
{
    if (!s_queue) return;
    uint8_t v = (uint8_t)id;
    xQueueSend(s_queue, &v, 0);
}

void page_alert()   { enqueue(SND_PAGE); }
void ack_blip()     { enqueue(SND_ACK); }
void volume_beep()  { enqueue(SND_VOL); }

// --- re-alert scheduling --------------------------------------------------

static bool     s_nagging = false;
static uint32_t s_started_ms = 0;
static uint32_t s_last_ms = 0;

void start_nagging()
{
    s_nagging = true;
    s_started_ms = millis();
    s_last_ms = millis();
}

void stop_nagging() { s_nagging = false; }
bool nagging()      { return s_nagging; }

void tick()
{
    if (!s_nagging) return;
    uint32_t now = millis();
    if (now - s_started_ms > REALERT_TIMEOUT_MS) { s_nagging = false; return; }
    if (now - s_last_ms >= REALERT_INTERVAL_MS) {
        s_last_ms = now;
        page_alert();
    }
}

} // namespace alert
