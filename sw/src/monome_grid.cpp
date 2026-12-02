// SPDX-License-Identifier: MIT
// Copyright (c) 2026 FREEPOET

#include "monome_grid.h"

#include <string.h>

namespace {

// Host -> device commands (monome mext serial protocol, grid subset).
enum : uint8_t {
    kSysQuery = 0x00,
    kSysGetId = 0x01,
    kSysSetId = 0x02,
    kSysGetOffset = 0x03,
    kSysSetOffset = 0x04,
    kSysGetSize = 0x05,
    kSysSetSize = 0x06,
    kSysGetAddr = 0x07,
    kSysSetAddr = 0x08,
    kSysGetVersion = 0x0F,

    kLedOff = 0x10,
    kLedOn = 0x11,
    kLedAllOff = 0x12,
    kLedAllOn = 0x13,
    kLedMap = 0x14,
    kLedRow = 0x15,
    kLedCol = 0x16,
    kLedIntensity = 0x17,
    kLevelSet = 0x18,
    kLevelAll = 0x19,
    kLevelMap = 0x1A,
    kLevelRow = 0x1B,
    kLevelCol = 0x1C,

    kKeyUp = 0x20,
    kKeyDown = 0x21,
};

// Device -> host responses.
enum : uint8_t {
    kRespQuery = 0x00,
    kRespId = 0x01,
    kRespOffset = 0x02,
    kRespSize = 0x03,
};

constexpr uint8_t kSectionGrid = 0x01;
constexpr uint8_t kQuadSize = 8;
constexpr int kMaxPayload = 34;

inline uint8_t alignToQuad(uint8_t value) {
    return static_cast<uint8_t>(value & ~(kQuadSize - 1));
}

}  // namespace

void MonomeGrid::begin(Stream &stream, uint8_t width, uint8_t height, const char *deviceId) {
    io_ = &stream;
    width_ = min<uint8_t>(width, kMaxWidth);
    height_ = min<uint8_t>(height, kMaxHeight);
    intensity_ = kMaxLevel;
    memset(id_, 0, sizeof(id_));
    strncpy(id_, deviceId, kIdLength);
    fill(0);
}

int MonomeGrid::payloadLength(uint8_t command) {
    switch (command) {
        case kSysSetId:
            return kIdLength;
        case kSysSetOffset:
        case kLedRow:
        case kLedCol:
        case kLevelSet:
            return 3;
        case kSysSetSize:
        case kSysSetAddr:
        case kLedOff:
        case kLedOn:
        case kKeyUp:
        case kKeyDown:
            return 2;
        case kLedIntensity:
        case kLevelAll:
            return 1;
        case kLedMap:
            return 2 + kQuadSize;
        case kLevelRow:
        case kLevelCol:
            return 2 + kQuadSize / 2;
        case kLevelMap:
            return 2 + (kQuadSize * kQuadSize) / 2;
        default:
            // Queries and unknown commands carry no payload.
            return 0;
    }
}

void MonomeGrid::poll() {
    if (io_ == nullptr) {
        return;
    }

    while (true) {
        const int available = io_->available();
        if (available <= 0) {
            return;
        }

        const int command = io_->peek();
        if (command < 0) {
            return;
        }

        const int length = payloadLength(static_cast<uint8_t>(command));
        if (available < 1 + length) {
            return;  // wait for the rest of the command
        }

        io_->read();
        uint8_t payload[kMaxPayload];
        for (int i = 0; i < length; ++i) {
            payload[i] = static_cast<uint8_t>(io_->read());
        }
        handle(static_cast<uint8_t>(command), payload);
    }
}

void MonomeGrid::handle(uint8_t command, const uint8_t *p) {
    switch (command) {
        case kSysQuery: {
            const uint8_t quads = static_cast<uint8_t>((width_ / kQuadSize) * (height_ / kQuadSize));
            const uint8_t reply[] = {kRespQuery, kSectionGrid, quads};
            writeBytes(reply, sizeof(reply));
            break;
        }
        case kSysGetId: {
            uint8_t reply[1 + kIdLength] = {kRespId};
            memcpy(reply + 1, id_, kIdLength);
            writeBytes(reply, sizeof(reply));
            break;
        }
        case kSysSetId:
            memcpy(id_, p, kIdLength);
            id_[kIdLength] = '\0';
            break;
        case kSysGetOffset: {
            const uint8_t reply[] = {kRespOffset, 1, 0, 0};
            writeBytes(reply, sizeof(reply));
            break;
        }
        case kSysGetSize: {
            const uint8_t reply[] = {kRespSize, width_, height_};
            writeBytes(reply, sizeof(reply));
            break;
        }

        case kLedOff:
            setLevel(p[0], p[1], 0);
            break;
        case kLedOn:
            setLevel(p[0], p[1], kMaxLevel);
            break;
        case kLedAllOff:
            fill(0);
            break;
        case kLedAllOn:
            fill(kMaxLevel);
            break;
        case kLedMap: {
            const uint8_t x0 = alignToQuad(p[0]);
            const uint8_t y0 = alignToQuad(p[1]);
            for (uint8_t row = 0; row < kQuadSize; ++row) {
                for (uint8_t col = 0; col < kQuadSize; ++col) {
                    setLevel(x0 + col, y0 + row, bitRead(p[2 + row], col) ? kMaxLevel : 0);
                }
            }
            break;
        }
        case kLedRow: {
            const uint8_t x0 = alignToQuad(p[0]);
            for (uint8_t col = 0; col < kQuadSize; ++col) {
                setLevel(x0 + col, p[1], bitRead(p[2], col) ? kMaxLevel : 0);
            }
            break;
        }
        case kLedCol: {
            const uint8_t y0 = alignToQuad(p[1]);
            for (uint8_t row = 0; row < kQuadSize; ++row) {
                setLevel(p[0], y0 + row, bitRead(p[2], row) ? kMaxLevel : 0);
            }
            break;
        }
        case kLedIntensity:
            intensity_ = min<uint8_t>(p[0], kMaxLevel);
            break;

        case kLevelSet:
            setLevel(p[0], p[1], p[2]);
            break;
        case kLevelAll:
            fill(p[0]);
            break;
        case kLevelMap: {
            // 64 four-bit levels, row-major, high nibble first.
            const uint8_t x0 = alignToQuad(p[0]);
            const uint8_t y0 = alignToQuad(p[1]);
            for (uint8_t i = 0; i < kQuadSize * kQuadSize; ++i) {
                const uint8_t packed = p[2 + i / 2];
                const uint8_t value = (i % 2 == 0) ? (packed >> 4) : (packed & 0x0F);
                setLevel(x0 + i % kQuadSize, y0 + i / kQuadSize, value);
            }
            break;
        }
        case kLevelRow: {
            const uint8_t x0 = alignToQuad(p[0]);
            for (uint8_t col = 0; col < kQuadSize; ++col) {
                const uint8_t packed = p[2 + col / 2];
                setLevel(x0 + col, p[1], (col % 2 == 0) ? (packed >> 4) : (packed & 0x0F));
            }
            break;
        }
        case kLevelCol: {
            const uint8_t y0 = alignToQuad(p[1]);
            for (uint8_t row = 0; row < kQuadSize; ++row) {
                const uint8_t packed = p[2 + row / 2];
                setLevel(p[0], y0 + row, (row % 2 == 0) ? (packed >> 4) : (packed & 0x0F));
            }
            break;
        }

        default:
            // Offsets, size/address changes, version and anything unknown
            // are accepted and ignored.
            break;
    }
}

void MonomeGrid::sendKey(uint8_t x, uint8_t y, bool pressed) {
    const uint8_t message[] = {pressed ? kKeyDown : kKeyUp, x, y};
    writeBytes(message, sizeof(message));
}

void MonomeGrid::flush() {
    if (io_ != nullptr) {
        io_->flush();
    }
}

uint8_t MonomeGrid::level(uint8_t x, uint8_t y) const {
    if (x >= width_ || y >= height_) {
        return 0;
    }
    const uint8_t base = levels_[y][x];
    if (intensity_ >= kMaxLevel || base == 0) {
        return base;
    }
    // Scale by global intensity, rounding up so lit cells stay visible.
    return static_cast<uint8_t>((base * (intensity_ + 1) + kMaxLevel) / (kMaxLevel + 1));
}

void MonomeGrid::setLevel(uint8_t x, uint8_t y, uint8_t level) {
    if (x < width_ && y < height_) {
        levels_[y][x] = min<uint8_t>(level, kMaxLevel);
    }
}

void MonomeGrid::fill(uint8_t level) {
    const uint8_t value = min<uint8_t>(level, kMaxLevel);
    for (uint8_t y = 0; y < kMaxHeight; ++y) {
        for (uint8_t x = 0; x < kMaxWidth; ++x) {
            levels_[y][x] = value;
        }
    }
}

void MonomeGrid::writeBytes(const uint8_t *data, size_t length) {
    if (io_ != nullptr) {
        io_->write(data, length);
    }
}
