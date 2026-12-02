// SPDX-License-Identifier: MIT
// Copyright (c) 2026 FREEPOET
//
// Debug output must never go to the USB CDC port: that port carries the
// monome protocol, and stray text (a space is 0x20 "key up", '!' is 0x21
// "key down") would be read by the host as key events.
//
// Build with -DOPENGRID_DEBUG_UART to print on UART0 (GP0 TX, GP1 RX)
// instead. Without it, logging compiles to nothing.

#ifndef OPENGRID_DEBUG_LOG_H
#define OPENGRID_DEBUG_LOG_H

#include <Arduino.h>

#ifdef OPENGRID_DEBUG_UART
#define OG_LOG_BEGIN() Serial1.begin(115200)
#define OG_LOG(...) Serial1.printf(__VA_ARGS__)
#else
#define OG_LOG_BEGIN() ((void)0)
#define OG_LOG(...) ((void)0)
#endif

#endif
