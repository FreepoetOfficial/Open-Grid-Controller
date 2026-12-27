// SPDX-License-Identifier: MIT
// Copyright (c) 2026 FREEPOET

#include <Adafruit_TinyUSB.h>
#include <pico/unique_id.h>

#include "cdc_port.h"
#include "debug_log.h"
#include "keypad.h"
#include "monome_grid.h"

namespace {

constexpr uint32_t kKeyScanIntervalMs = 4;
constexpr uint32_t kLedRefreshIntervalMs = 8;

char manufacturerString[] = "monome";
char productString[] = "monome";
// "m" + 7 digits, derived from the RP2040 flash unique ID so that several
// grids on one host get distinct serial numbers.
char serialString[9] = "m0000000";

CdcPort usbPort;
MonomeGrid monome;
Keypad grid;
uint8_t lastLevels[Keypad::kKeyCount] = {0};
uint32_t lastKeyScanMs = 0;
uint32_t lastLedRefreshMs = 0;

void makeSerialString() {
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);

    uint32_t hash = 2166136261u;  // FNV-1a over the 8-byte ID
    for (uint8_t i = 0; i < PICO_UNIQUE_BOARD_ID_SIZE_BYTES; ++i) {
        hash = (hash ^ id.id[i]) * 16777619u;
    }

    uint32_t number = hash % 10000000u;
    for (int i = 7; i >= 1; --i) {
        serialString[i] = static_cast<char>('0' + number % 10);
        number /= 10;
    }
}

// Adafruit TinyUSB always describes the device as a composite (IAD) one. For a
// single CDC interface that makes Windows add "&MI_00" to the instance ID and
// ignore the serial number, so serialosc cannot match the device. Describe it
// as a plain CDC device instead. The library has no setter for this, but the
// device descriptor is its first member; check that before changing anything.
void usePlainCdcDescriptor() {
    auto *descriptor = reinterpret_cast<tusb_desc_device_t *>(&TinyUSBDevice);
    if (descriptor->bLength != sizeof(tusb_desc_device_t) ||
        descriptor->bDescriptorType != TUSB_DESC_DEVICE ||
        descriptor->bDeviceClass != TUSB_CLASS_MISC) {
        OG_LOG("[USB] unexpected descriptor layout, left unchanged\n");
        return;
    }
    descriptor->bDeviceClass = TUSB_CLASS_CDC;
    descriptor->bDeviceSubClass = 0;
    descriptor->bDeviceProtocol = 0;
}

// Keypad indexes keys column-major: index = x * kRows + y.
uint8_t keyIndex(uint8_t x, uint8_t y) {
    return static_cast<uint8_t>(x * Keypad::kRows + y);
}

void processKeyInput() {
    for (uint8_t index = 0; index < grid.getTotalKeys(); ++index) {
        const uint8_t x = index / Keypad::kRows;
        const uint8_t y = index % Keypad::kRows;

        if (grid.wasKeyPressed(index)) {
            monome.sendKey(x, y, true);
        } else if (grid.wasKeyReleased(index)) {
            monome.sendKey(x, y, false);
        }
    }
}

void sendLeds() {
    bool dirty = false;

    for (uint8_t y = 0; y < Keypad::kRows; ++y) {
        for (uint8_t x = 0; x < Keypad::kCols; ++x) {
            const uint8_t index = keyIndex(x, y);
            const uint8_t value = monome.level(x, y);
            if (value == lastLevels[index]) {
                continue;
            }
            grid.setPixelColor(index, value);
            lastLevels[index] = value;
            dirty = true;
        }
    }

    if (dirty || grid.needsLedSync()) {
        grid.update();
    }
}

}  // namespace

void setup() {
    OG_LOG_BEGIN();

    // The core has already started USB, so disconnect while changing the
    // descriptors: otherwise the host may have read the old ones.
    TinyUSBDevice.detach();
    makeSerialString();
    TinyUSBDevice.setManufacturerDescriptor(manufacturerString);
    TinyUSBDevice.setProductDescriptor(productString);
    TinyUSBDevice.setSerialDescriptor(serialString);

    Serial.begin(115200);
    usePlainCdcDescriptor();
    delay(50);
    TinyUSBDevice.attach();

    const uint32_t mountDeadline = millis() + 3000;
    while (!TinyUSBDevice.mounted() && millis() < mountDeadline) {
        delay(1);
    }

    monome.begin(usbPort, Keypad::kCols, Keypad::kRows, "OpenGrid");
    grid.begin();

    OG_LOG("[USB] monome grid ready, serial %s\n", serialString);
}

void loop() {
    monome.poll();

    const uint32_t now = millis();
    if (now - lastKeyScanMs >= kKeyScanIntervalMs) {
        grid.scanKeypad();
        processKeyInput();
        lastKeyScanMs = now;
    }

    if (now - lastLedRefreshMs >= kLedRefreshIntervalMs) {
        sendLeds();
        lastLedRefreshMs = now;
    }

    monome.flush();
}
