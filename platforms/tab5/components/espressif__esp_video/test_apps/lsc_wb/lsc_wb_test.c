/* SPDX-License-Identifier: ESPRESSIF MIT */
#include "../../private_include/esp_video_isp_lsc_wb.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define ONE  ESP_VIDEO_LSC_WB_ONE
#define MAX  ESP_VIDEO_LSC_WB_RAW_MAX

static uint32_t rng = 7654321;
static double random_double(double low, double high)
{
    rng = rng * 1664525u + 1013904223u;
    return low + (high - low) * (double)(rng >> 8) / 16777215.0;
}

static uint32_t to_raw(double gain)
{
    return (uint32_t)floor(gain * ONE + 0.5);
}

/* The cell keeps its channel ratios: compare against the unscaled products. */
static void check_ratios(const uint32_t in[4], float r, float b, const uint32_t out[4], float scale)
{
    const double wb[4] = {r, 1.0, 1.0, b};
    for (int c = 0; c < 4; c++) {
        double shading = in ? (double)(in[c] & MAX) : (double)ONE;
        double expected = shading * wb[c] * scale;
        assert(out[c] <= MAX);
        assert(fabs((double)out[c] - expected) <= 0.5 + 1e-3); /* float rounding */
    }
}

int main(void)
{
    uint32_t out[4];
    float s;

    /* No shading table, unity gains: unity cell. */
    s = esp_video_lsc_wb_combine_cell(NULL, 1.0f, 1.0f, out);
    assert(s == 1.0f);
    assert(out[0] == ONE && out[1] == ONE && out[2] == ONE && out[3] == ONE);

    /* No shading table, gains from a Tab5 log: plain white balance gains. */
    s = esp_video_lsc_wb_combine_cell(NULL, 1.9655f, 1.5985f, out);
    assert(s == 1.0f);
    assert(out[0] == to_raw(1.9655) && out[1] == ONE && out[2] == ONE && out[3] == to_raw(1.5985));

    /* SC202CS corner (ct 2410): R 3.32, G 2.31, B 2.17 overflows on R. */
    const uint32_t corner[4] = {to_raw(3.32), to_raw(2.31), to_raw(2.30), to_raw(2.17)};
    s = esp_video_lsc_wb_combine_cell(corner, 1.9655f, 1.5985f, out);
    assert(s < 1.0f && s > 0.5f);
    assert(out[0] == MAX);
    check_ratios(corner, 1.9655f, 1.5985f, out, s);
    /* Clipped highlights stay white only while every channel gain is >= 1. */
    for (int c = 0; c < 4; c++) {
        assert(out[c] >= ONE);
    }

    /* Exactly at the limit: no scaling. */
    const uint32_t at_limit[4] = {MAX, ONE, ONE, ONE};
    s = esp_video_lsc_wb_combine_cell(at_limit, 1.0f, 1.0f, out);
    assert(s == 1.0f && out[0] == MAX && out[1] == ONE);

    /* Just above the limit: scaled, still within range. */
    s = esp_video_lsc_wb_combine_cell(at_limit, 1.001f, 1.0f, out);
    assert(s < 1.0f);
    assert(out[0] == MAX);
    check_ratios(at_limit, 1.001f, 1.0f, out, s);

    /* Bits above the 10-bit gain field are ignored. */
    const uint32_t dirty[4] = {ONE | 0xfffffc00u, ONE | 0x400u, ONE, ONE | 0x80000000u};
    s = esp_video_lsc_wb_combine_cell(dirty, 1.0f, 1.0f, out);
    assert(s == 1.0f);
    assert(out[0] == ONE && out[1] == ONE && out[2] == ONE && out[3] == ONE);

    /* Invalid gains fall back to 1 and are reported. */
    bool invalid = false;
    assert(esp_video_lsc_wb_sanitize_gain(2.0f, &invalid) == 2.0f && !invalid);
    assert(esp_video_lsc_wb_sanitize_gain(0.0f, &invalid) == 1.0f && invalid);
    invalid = false;
    assert(esp_video_lsc_wb_sanitize_gain(-1.0f, &invalid) == 1.0f && invalid);
    invalid = false;
    assert(esp_video_lsc_wb_sanitize_gain(NAN, &invalid) == 1.0f && invalid);
    invalid = false;
    assert(esp_video_lsc_wb_sanitize_gain(INFINITY, &invalid) == 1.0f && invalid);

    /* Randomized cells across the shading and gain ranges seen on SC202CS. */
    for (int n = 0; n < 10000; n++) {
        uint32_t in[4];
        for (int c = 0; c < 4; c++) {
            in[c] = to_raw(random_double(0.95, 3.6));
        }
        float r = (float)random_double(0.5, 3.9);
        float b = (float)random_double(0.5, 3.9);
        s = esp_video_lsc_wb_combine_cell(in, r, b, out);
        assert(s > 0.0f && s <= 1.0f);
        check_ratios(in, r, b, out, s);
        if (s < 1.0f) {
            uint32_t peak = 0;
            for (int c = 0; c < 4; c++) {
                peak = out[c] > peak ? out[c] : peak;
            }
            assert(peak >= MAX - 1);
        }
    }

    printf("lsc_wb_test: all checks passed\n");
    return 0;
}
