// SPDX-License-Identifier: MIT
// Copyright (c) 2026 FREEPOET
//
// Stream over the USB CDC port that also transmits while DTR is low.
//
// Adafruit_USBD_CDC::write() discards data until the host raises DTR.
// serialosc on Windows opens the port without doing so, and would never see
// the replies it uses to recognise a grid. Writing to TinyUSB directly avoids
// that check.

#ifndef OPENGRID_CDC_PORT_H
#define OPENGRID_CDC_PORT_H

#include <Adafruit_TinyUSB.h>
#include <Arduino.h>

class CdcPort : public Stream {
public:
    int available() override { return Serial.available(); }
    int read() override { return Serial.read(); }
    int peek() override { return Serial.peek(); }
    void flush() override { tud_cdc_write_flush(); }

    size_t write(uint8_t value) override { return write(&value, 1); }

    size_t write(const uint8_t *data, size_t length) override {
        size_t sent = 0;
        const uint32_t start = millis();
        while (sent < length && tud_ready()) {
            sent += tud_cdc_write(data + sent, length - sent);
            if (sent < length) {
                tud_cdc_write_flush();
                // A host that stops reading must not stall the key scan.
                if (millis() - start >= kWriteTimeoutMs) {
                    break;
                }
                yield();
            }
        }
        return sent;
    }

    using Print::write;

private:
    static constexpr uint32_t kWriteTimeoutMs = 20;
};

#endif
