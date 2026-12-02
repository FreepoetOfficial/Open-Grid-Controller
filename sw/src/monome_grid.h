// SPDX-License-Identifier: MIT
// Copyright (c) 2026 FREEPOET
//
// Minimal monome "mext" serial protocol endpoint for a variable-brightness
// grid. Written from the public protocol description
// (https://monome.org/docs/serialosc/serial.txt); only the grid-related
// commands are implemented.

#ifndef OPENGRID_MONOME_GRID_H
#define OPENGRID_MONOME_GRID_H

#include <Arduino.h>

class MonomeGrid {
public:
    static constexpr uint8_t kMaxWidth = 16;
    static constexpr uint8_t kMaxHeight = 16;
    static constexpr uint8_t kIdLength = 32;
    static constexpr uint8_t kMaxLevel = 15;

    // stream: the USB CDC port the host (serialosc etc.) talks to.
    void begin(Stream &stream, uint8_t width, uint8_t height, const char *deviceId);

    // Parse every complete command waiting in the input buffer.
    void poll();

    // Report a key transition to the host.
    void sendKey(uint8_t x, uint8_t y, bool pressed);

    // Push queued output to the host.
    void flush();

    // LED level of a cell with the global intensity (0x17) applied, 0..15.
    uint8_t level(uint8_t x, uint8_t y) const;

    uint8_t width() const { return width_; }
    uint8_t height() const { return height_; }

private:
    Stream *io_ = nullptr;
    uint8_t width_ = 0;
    uint8_t height_ = 0;
    uint8_t intensity_ = kMaxLevel;
    char id_[kIdLength + 1] = {0};
    uint8_t levels_[kMaxHeight][kMaxWidth] = {{0}};

    static int payloadLength(uint8_t command);
    void handle(uint8_t command, const uint8_t *payload);

    void setLevel(uint8_t x, uint8_t y, uint8_t level);
    void fill(uint8_t level);
    void writeBytes(const uint8_t *data, size_t length);
};

#endif
