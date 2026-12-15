/*
 * SPDX-FileCopyrightText: 2026 Tab5 UserDemo contributors
 *
 * SPDX-License-Identifier: ESPRESSIF MIT
 */

#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* ESP32-P4 rev 1.x has LSC but no WBG block. Applying the white balance gains
 * in LSC keeps them before demosaic and CCM, where the pixel data is clipped
 * after the gain, as rev 3.0's WBG does. Folding the gains into the CCM instead
 * turns clipped highlights pink: the CCM subtracts the amplified R and B from a
 * G channel that the sensor already clipped.
 */
#if defined(ESP_PLATFORM)
#include "sdkconfig.h"
#include "esp_video_caps.h"
#if CONFIG_IDF_TARGET_ESP32P4 && CONFIG_ESP32P4_REV_MIN_FULL < 300 && \
    ESP_VIDEO_ISP_DEVICE_LSC && !ESP_VIDEO_ISP_DEVICE_WBG
#define ESP_VIDEO_ISP_LSC_WB 1
#endif
#endif

/* Raw LSC gain layout of the ISP: bits [9:8] integer, bits [7:0] fraction. */
#define ESP_VIDEO_LSC_WB_FRAC_BITS      8
#define ESP_VIDEO_LSC_WB_ONE            (1u << ESP_VIDEO_LSC_WB_FRAC_BITS)
#define ESP_VIDEO_LSC_WB_RAW_MAX        0x3ffu      /* 3.996 */

/* Channel order of one grid cell. */
enum {
    ESP_VIDEO_LSC_WB_R = 0,
    ESP_VIDEO_LSC_WB_GR,
    ESP_VIDEO_LSC_WB_GB,
    ESP_VIDEO_LSC_WB_B,
    ESP_VIDEO_LSC_WB_CHANNELS,
};

/* A white balance gain that is not finite or not positive falls back to 1.
 * Sets *invalid in that case and leaves it untouched otherwise.
 */
static inline float esp_video_lsc_wb_sanitize_gain(float gain, bool *invalid)
{
    if (!isfinite(gain) || gain <= 0.0f) {
        *invalid = true;
        return 1.0f;
    }
    return gain;
}

/* Combine one LSC grid cell with the white balance gains.
 *
 * in:  raw shading gains (R, Gr, Gb, B), or NULL for unity (no shading table).
 * out: raw combined gains, each within [0, ESP_VIDEO_LSC_WB_RAW_MAX].
 * Gains must already be sanitized.
 *
 * When any channel would exceed the LSC range, all four channels of the cell
 * are scaled by the same factor. That keeps the cell's color correction and
 * white balance and gives up only part of its brightness correction (the
 * corner gets darker), instead of clipping one channel and tinting the cell.
 *
 * Returns the factor applied to the cell: 1 when it fits, below 1 otherwise.
 */
static inline float esp_video_lsc_wb_combine_cell(const uint32_t in[ESP_VIDEO_LSC_WB_CHANNELS],
                                                  float red_gain, float blue_gain,
                                                  uint32_t out[ESP_VIDEO_LSC_WB_CHANNELS])
{
    /* Single precision: the P4 FPU has no double support, and values stay below 2^12. */
    const float wb[ESP_VIDEO_LSC_WB_CHANNELS] = {red_gain, 1.0f, 1.0f, blue_gain};
    const float raw_max = (float)ESP_VIDEO_LSC_WB_RAW_MAX;
    float value[ESP_VIDEO_LSC_WB_CHANNELS];
    float peak = 0.0f;

    for (int c = 0; c < ESP_VIDEO_LSC_WB_CHANNELS; c++) {
        float shading = in ? (float)(in[c] & ESP_VIDEO_LSC_WB_RAW_MAX) : (float)ESP_VIDEO_LSC_WB_ONE;
        value[c] = shading * wb[c];
        peak = fmaxf(peak, value[c]);
    }

    float scale = peak > raw_max ? raw_max / peak : 1.0f;
    for (int c = 0; c < ESP_VIDEO_LSC_WB_CHANNELS; c++) {
        float raw = floorf(value[c] * scale + 0.5f);
        out[c] = raw >= raw_max ? ESP_VIDEO_LSC_WB_RAW_MAX : (uint32_t)raw;
    }

    return scale;
}
