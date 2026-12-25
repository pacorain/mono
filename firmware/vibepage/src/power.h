#pragma once

// Battery-related policy in one place.
//
// The default build uses the stock arduino-esp32 libraries, which are compiled
// without ESP-IDF power management. There, savings come from switching off
// hardware vibepage never uses, and from dropping the CPU clock while the
// screen is off. A build with CONFIG_PM_ENABLE and tickless idle (see the
// README) also gets dynamic frequency scaling and automatic light sleep.

namespace power {

// Call once, right after instance.begin(). Switches off rails for hardware
// vibepage doesn't use (GPS, NFC, SD card, LoRa radio, speaker amp) and sets
// up power management if the build supports it.
void begin();

// Screen on: full CPU clock for LVGL. Screen off: lowest clock WiFi allows.
void set_screen_on(bool on);

// Light sleep is held off while USB power is present, so the USB serial
// console keeps working on the bench. Call whenever VBUS may have changed.
void set_usb_power(bool present);

// True when this build can enter automatic light sleep.
bool light_sleep_supported();

// RAII guard: while one exists, the chip stays out of light sleep. Use it
// around anything clocked by a peripheral that stops in sleep (I2S audio,
// timed haptic patterns). A no-op on builds without power management.
class AwakeHold {
public:
    AwakeHold();
    ~AwakeHold();
    AwakeHold(const AwakeHold &) = delete;
    AwakeHold &operator=(const AwakeHold &) = delete;
};

} // namespace power
