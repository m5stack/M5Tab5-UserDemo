/* SPDX-License-Identifier: ESPRESSIF MIT */
#include "../../private_include/esp_video_isp_ccm_range.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
static const float limit = 4.0f - 1.0f / 1024.0f;
static const float identity[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
static void check(const float m[3][3], float r, float b, float scale)
{
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            assert(isfinite(m[i][j]) && fabsf(m[i][j]) <= limit);
        if (scale >= 0)
            assert(fabs(m[i][0] / (double)r + m[i][1] + m[i][2] / (double)b - scale) < 0.00001);
    }
}
static uint32_t rng = 1234567;
static float random_float(float low, float high)
{
    rng = rng * 1664525u + 1013904223u;
    return low + (high - low) * (float)(rng >> 8) / 16777215.0f;
}
int main(void)
{
    float out[3][3];
    esp_video_ccm_range_result_t s = esp_video_ccm_fit_range(identity, 2, 3, limit, out);
    assert(s.strength == 1 && s.wb_scale == 1 && !s.invalid_input);
    assert(out[0][0] == 2 && out[1][1] == 1 && out[2][2] == 3);
    check(out, 2, 3, 1);
    const float logged[3][3] = {
        {2.0848615f, -0.8f, -0.2848615f}, {-0.45f, 1.67f, -0.22f}, {-0.36f, -0.59f, 1.95f}};
    s = esp_video_ccm_fit_range(logged, 2, 1, limit, out);
    assert(fabsf(s.original_peak - 4.169723f) < 0.00001f);
    assert(s.strength > 0.9f && s.strength < 1 && s.wb_scale == 1);
    assert(fabsf(out[0][1] - s.strength * logged[0][1]) < 0.00001f);
    check(out, 2, 1, 1);
    const float negative[3][3] = {{3, -8, 6}, {0, 1, 0}, {0, 0, 1}};
    s = esp_video_ccm_fit_range(negative, 1, 1, limit, out);
    assert(s.strength < 1);
    assert(fabsf(out[0][1] + limit) < 0.00001f);
    check(out, 1, 1, 1);
    const float sensor_2292k[3][3] = {{2.3384f, -0.0453f, -1.2931f},
                                    {-0.7008f, 2.0795f, -0.3787f},
                                    {-0.7768f, -2.7677f, 4.5445f}};
    s = esp_video_ccm_fit_range(sensor_2292k, 1, 1, limit, out);
    assert(s.strength < 1);
    check(out, 1, 1, 1);
    s = esp_video_ccm_fit_range(identity, 8, 2, limit, out);
    assert(s.wb_scale < 1 && s.strength == 1);
    check(out, 8, 2, s.wb_scale);
    s = esp_video_ccm_fit_range(identity, limit, limit, limit, out);
    assert(s.strength == 1 && s.wb_scale == 1);
    check(out, limit, limit, 1);
    s = esp_video_ccm_fit_range(logged, limit, 1, limit, out);
    assert(s.strength == 0);
    check(out, limit, 1, 1);
    const float invalid[3][3] = {{NAN, 0, 0}, {0, INFINITY, 0}, {0, 0, 1}};
    s = esp_video_ccm_fit_range(invalid, 2, 3, limit, out);
    assert(s.invalid_input && s.strength == 0);
    check(out, 2, 3, 1);
    s = esp_video_ccm_fit_range(identity, NAN, -1, limit, out);
    assert(s.invalid_input && out[0][0] == 1 && out[2][2] == 1);
    check(out, 1, 1, 1);
    const float huge[3][3] = {{FLT_MAX, -FLT_MAX, 1}, {1, 1, 1}, {1, 1, 1}};
    esp_video_ccm_fit_range(huge, FLT_MAX, FLT_MAX, limit, out);
    check(out, 1, 1, -1);
    for (int n = 0; n < 10000; n++) {
        float c[3][3];
        for (int i = 0; i < 3; i++) {
            double off_sum = 0;
            for (int j = 0; j < 3; j++)
                if (i != j) {
                    c[i][j] = random_float(-10, 10);
                    off_sum += c[i][j];
                }
            c[i][i] = (float)(1.0 - off_sum);
        }
        float r = random_float(0.5f, 8), b = random_float(0.5f, 8);
        s = esp_video_ccm_fit_range(c, r, b, limit, out);
        assert(s.strength >= 0 && s.strength <= 1 && s.wb_scale > 0 && s.wb_scale <= 1 && !s.invalid_input);
        check(out, r, b, s.wb_scale);
    }
    puts("CCM tests passed: logged overflow, boundaries, WB ratios, invalid inputs, 10000 random matrices");
    return 0;
}
