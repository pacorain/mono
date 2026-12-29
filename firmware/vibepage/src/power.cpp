#include "power.h"

#include <LilyGoLib.h>
#include <sdkconfig.h>

#include "config.h"

#if CONFIG_PM_ENABLE
#include <esp_pm.h>
#endif

namespace power {

static bool s_screen_on = true;
static bool s_usb       = true;   // assume the bench until told otherwise

#if CONFIG_PM_ENABLE

static esp_pm_lock_handle_t s_no_sleep = nullptr;
static bool                 s_pm_ok    = false;

static void apply()
{
    esp_pm_config_t cfg = {};
    cfg.max_freq_mhz = s_screen_on ? PM_MAX_CPU_MHZ : CPU_MHZ_ASLEEP;
    cfg.min_freq_mhz = PM_MIN_CPU_MHZ;
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
    cfg.light_sleep_enable = !s_usb;
#else
    cfg.light_sleep_enable = false;
#endif
    esp_err_t err = esp_pm_configure(&cfg);
    s_pm_ok = (err == ESP_OK);
    if (!s_pm_ok) Serial.printf("[power] esp_pm_configure failed: %d\n", err);
}

bool light_sleep_supported() { return CONFIG_FREERTOS_USE_TICKLESS_IDLE && s_pm_ok; }

AwakeHold::AwakeHold()
{
    if (s_no_sleep) esp_pm_lock_acquire(s_no_sleep);
}

AwakeHold::~AwakeHold()
{
    if (s_no_sleep) esp_pm_lock_release(s_no_sleep);
}

#else // no ESP-IDF power management in this build

static void apply()
{
    // WiFi needs the CPU at 80 MHz or more. setCpuFrequencyMhz() keeps the
    // APB clock (and so UART, I2C, SPI and I2S timing) where it was.
    uint32_t want = s_screen_on ? CPU_MHZ_AWAKE : CPU_MHZ_ASLEEP;
    if (getCpuFrequencyMhz() != want) setCpuFrequencyMhz(want);
}

bool light_sleep_supported() { return false; }

AwakeHold::AwakeHold() {}
AwakeHold::~AwakeHold() {}

#endif

void begin()
{
    // LilyGoLib's begin() drives every expander rail high. vibepage uses the
    // display, keyboard, encoder, haptics and (briefly) the speaker; the rest
    // would otherwise sit powered all day. The GPS receiver alone is tens of
    // mA. Later stages switch the radio back on when MeshCore needs it.
    instance.powerControl(POWER_GPS, false);
    instance.powerControl(POWER_NFC, false);
    instance.powerControl(POWER_SD_CARD, false);
    instance.powerControl(POWER_RADIO, false);
    instance.powerControl(POWER_SPEAK, false);

#if CONFIG_PM_ENABLE
    if (!s_no_sleep) esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "awake", &s_no_sleep);
#endif
    apply();
    Serial.printf("[power] cpu %lu MHz, light sleep %s\n",
                  (unsigned long)getCpuFrequencyMhz(),
                  light_sleep_supported() ? "available" : "not in this build");
}

void set_screen_on(bool on)
{
    if (on == s_screen_on) return;
    s_screen_on = on;
    apply();
}

void set_usb_power(bool present)
{
    if (present == s_usb) return;
    s_usb = present;
    apply();
}

} // namespace power
