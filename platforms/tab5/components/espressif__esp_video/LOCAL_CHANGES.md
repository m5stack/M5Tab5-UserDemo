# Tab5 local esp_video changes

Based on registry `espressif/esp_video` **2.5.0**, upstream commit
`b15af0372a792a0ec86f4520775c254ae8fdc0d4`. The main manifest selects this
directory with `override_path`. Other camera component versions remain unchanged.
Registry integrity metadata (`.component_hash`, `CHECKSUMS.json`) is not copied.

## CCM adaptation for ESP32-P4 revisions below 3.0

`src/device/esp_video_isp_device.c` uses the helper in
`private_include/esp_video_isp_ccm_range.h` only for configured revisions below
3.0. Both white-balance and CCM updates use this path. New P4 revisions retain
the upstream independent WBG/CCM path.

With a configured minimum revision of 1.0 or later, the white-balance gains go
through LSC instead (next section) and `D` is the identity here; the helper then
only limits the CCM itself. Below 1.0 there is no LSC and the merge below applies.

Without LSC, old P4 merges white-balance gains into its CCM. The helper chooses the largest
valid strength in `M = [I + strength * (C - I)] * D`, where
`D = diag(red_gain, 1, blue_gain)`. The limit uses the driver's integer/fraction
bits with one fractional step of margin. Valid matrices retain full strength.
Reduced strength preserves neutral white if the original CCM rows sum to one,
at the cost of weaker color correction.

If white-balance gains alone exceed the range, a common factor scales all three
gains, preserving their ratios but reducing brightness. Invalid gains fall back
to unity; a non-finite CCM falls back to identity. Warnings report the original
peak, strength, gains, common scale and invalid-input flag, at most once every
five seconds per ISP device.

The host C test `test_apps/ccm_range/ccm_range_test.c` covers the `4.169723`
overflow case, positive/negative boundaries, neutral white, abnormal inputs
and 10,000 randomized matrices. Compile it with assertions enabled and without
fast-math.

Configure the chip family through the existing `idf.py menuconfig` workflow;
there are no additional board-selection commands or project options. ESP-IDF 6.x
is not supported; see the repository README.

## White balance through LSC on ESP32-P4 revisions 1.x

For `CONFIG_ESP32P4_REV_MIN_FULL` from 100 to below 300 (`ESP_VIDEO_ISP_LSC_WB`
in `private_include/esp_video_isp_lsc_wb.h`), the ISP device applies the
white-balance gains in LSC rather than in the CCM. LSC works before demosaic
and CCM and clips its output, as the WBG block of revision 3.0 does. With the
gains inside the CCM, a highlight that the sensor clipped in G but not in R and
B turned pink, because the CCM subtracts the amplified R and B from G.

- The combined table is the IPA shading table, or unity without one, times the
  red gain on R and the blue gain on B. LSC stays enabled on these revisions
  even when IPA sends no shading table.
- LSC gains are 2.8 fixed point (below 4). When a grid cell would exceed that,
  all four channels of the cell are scaled by one factor: the cell keeps its
  color correction and white balance and loses part of its vignetting
  correction, so corners get darker instead of tinted. With the SC202CS tables
  about a quarter to a third of the cells are scaled at typical gains.
- The AWB statistics are sampled after LSC. To keep IPA's input unchanged, the
  pipeline divides `sum_r`/`sum_b` by the applied gains, and the ISP device
  scales the AWB white-patch R/G and B/G ranges by the same gains, clamped to
  the register fields. The range is refreshed only after the gains move by more
  than 2%, because reconfiguring pauses the statistics.
- The CCM is no longer combined with the gains, so it keeps its full strength.
- A warning reports the gains, whether a shading table is present, the number of
  scaled cells and the smallest factor once per stream, and again on invalid
  gains.

The host C test `test_apps/lsc_wb/lsc_wb_test.c` covers unity and plain gains,
the SC202CS corner overflow, the exact limit, masking of unused bits, invalid
gains and 10,000 randomized cells. Compile it like the CCM test.

AWB uses the model from the selected IPA configuration on every revision, as
upstream does. An earlier local change forced gray-world AWB for SC202CS on
old P4 against the pink cast; with the sensor black level handled in the
application and the gains moved into LSC, it is no longer needed and was removed.

## Camera startup and refresh synchronization

`platforms/tab5/main/hal/components/hal_camera.cpp` retains overlapping camera
DQBUF with LVGL refresh, double display buffers and bounded refresh callback
registration. Registration uses positive lock-wait slices of at most 20 ms and
an overall 1000 ms timeout, checks stop requests and yields between failures.
Cancellation uses normal cleanup.
