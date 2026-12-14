/*
 * SPDX-FileCopyrightText: 2026 Tab5 UserDemo contributors
 *
 * SPDX-License-Identifier: ESPRESSIF MIT
 */

#pragma once

#include <float.h>
#include <math.h>
#include <stdbool.h>

typedef struct {
    float strength;
    float wb_scale;
    float original_peak;
    bool invalid_input;
} esp_video_ccm_range_result_t;

/* Limit the final C * D matrix, rather than clipping individual coefficients.
 * Blending C toward identity preserves neutral white when C's rows sum to one.
 * Double intermediates also handle very large, finite input coefficients.
 * limit must be positive and finite (provided from the ISP's fixed-point bits).
 */
static inline esp_video_ccm_range_result_t esp_video_ccm_fit_range(
    const float ccm[3][3], float red_gain, float blue_gain, float limit,
    float output[3][3])
{
    esp_video_ccm_range_result_t result = {1.0f, 1.0f, 0.0f, false};
    double gain[3] = {red_gain, 1.0, blue_gain};
    bool valid_ccm = true;
    for (int j = 0; j < 3; j++) {
        if (!isfinite(gain[j]) || gain[j] <= 0.0) {
            gain[j] = 1.0;
            result.invalid_input = true;
        }
        for (int i = 0; i < 3; i++) {
            valid_ccm = valid_ccm && isfinite(ccm[i][j]);
        }
    }
    result.invalid_input |= !valid_ccm;

    /* If D alone is outside the range, a common scale preserves WB ratios.
     * This exceptional fallback reduces brightness as well as channel gains.
     */
    double largest_gain = fmax(gain[0], fmax(gain[1], gain[2]));
    double wb_scale = largest_gain > limit ? (double)limit / largest_gain : 1.0;
    result.wb_scale = (float)wb_scale;
    for (int j = 0; j < 3; j++) {
        gain[j] *= wb_scale;
    }

    /* M(alpha) = D + alpha * (C - I) * D. D is now a valid baseline.
     * Each coefficient yields an upper bound on alpha; use the smallest one.
     */
    double strength = 1.0;
    double peak = 0.0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            double identity = i == j ? 1.0 : 0.0;
            double c = valid_ccm ? ccm[i][j] : identity;
            double base = identity * gain[j];
            double delta = (c - identity) * gain[j];
            peak = fmax(peak, fabs(c * gain[j] / wb_scale));
            if (delta > 0.0) {
                strength = fmin(strength, ((double)limit - base) / delta);
            } else if (delta < 0.0) {
                strength = fmin(strength, (-(double)limit - base) / delta);
            }
        }
    }
    strength = fmax(0.0, fmin(1.0, strength));
    if (strength < 1.0) {
        /* Leave enough margin for the final conversion back to float. */
        strength *= 1.0 - 4.0 * FLT_EPSILON;
    }
    result.strength = valid_ccm ? (float)strength : 0.0f;
    result.original_peak = (float)fmin(peak, FLT_MAX);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            double identity = i == j ? 1.0 : 0.0;
            double c = valid_ccm ? ccm[i][j] : identity;
            double value = (identity + strength * (c - identity)) * gain[j];
            /* Only removes floating-point roundoff at the selected boundary. */
            output[i][j] = (float)fmax(-(double)limit, fmin((double)limit, value));
        }
    }
    return result;
}
