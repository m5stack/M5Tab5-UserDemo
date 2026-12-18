/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

/**
 * Board variant selected at build time.
 *
 * TAB5_BOARD_TAB5X is 1 for Tab5X (ESP32-P4 rev >= 3.0) and 0 for Tab5 (ESP32-P4 rev < 3.0).
 * The two chip families are not binary compatible, so one firmware image only ever runs on one
 * variant and the choice is a compile-time constant, not a runtime query.
 *
 * - ESP-IDF build: derived from CONFIG_ESP32P4_SELECTS_REV_LESS_V3 in main/CMakeLists.txt.
 * - Desktop build: the TAB5_BOARD_TAB5X CMake option (defaults to Tab5X).
 *
 * The variant picks the launcher artwork and layout, and gates Tab5X-only hardware such as the
 * Ext.Port1 power switch.
 */
#ifndef TAB5_BOARD_TAB5X
#error "TAB5_BOARD_TAB5X must be defined by the platform build (1: Tab5X, 0: Tab5)"
#endif

/**
 * Product name of the variant as users see it: the Wi-Fi AP SSID and the page the AP serves.
 */
#if TAB5_BOARD_TAB5X
#define TAB5_BOARD_NAME "M5Tab5X"
#else
#define TAB5_BOARD_NAME "M5Tab5"
#endif

/**
 * SSID of the open Wi-Fi access point the demo starts. The HAL uses it for the AP and the
 * launcher shows the same string, so change it here only. Must stay within 32 bytes.
 */
#define TAB5_BOARD_WIFI_AP_SSID TAB5_BOARD_NAME "-UserDemo-WiFi"

// Both boards show the same firmware version at startup and in the P4 panel.
#define TAB5_FIRMWARE_VERSION "V1.0"
