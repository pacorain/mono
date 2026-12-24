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

// DRV2605 waveform ids. 47 is "Buzz 1 - 100%", 1 is "Strong Click - 100%".
static const uint8_t HAPTIC_ALERT = 47;
static const uint8_t HAPTIC_ACK   = 1;

enum SoundId : uint8_t { SND_PAGE = 0, SND_ACK = 1, SND_VOL = 2 };

// A tone pattern is a list of steps; freq_hz == 0 means silence.
struct ToneStep { uint16_t freq_hz; uint16_t ms; };

static const ToneStep PATTERN_PAGE[] = {
    {2093, 120}, {0, 70}, {2093, 120}, {0, 70}, {2093, 120}, {0, 70},
};
static const ToneStep PATTERN_ACK[] = {
    {1568, 70}, {0, 40}, {2093, 110},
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

    const size_t ramp = SAMPLE_RATE / 200; // 5 ms
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        size_t len = (size_t)steps[i].ms * SAMPLE_RATE / 1000;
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

static void buzz(uint8_t effect, uint8_t times)
{
    instance.setHapticEffects(effect);
    for (uint8_t i = 0; i < times; i++) {
        instance.vibrator();
        vTaskDelay(pdMS_TO_TICKS(180));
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
            buzz(HAPTIC_ALERT, 3);
            if (!settings::silent() && settings::volume() > 0) play(s_page_tone);
        } else if (id == SND_ACK) {
            buzz(HAPTIC_ACK, 1);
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
