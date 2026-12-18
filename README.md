# M5Tab5 User Demo

User demo source code of [M5Tab5](https://docs.m5stack.com/en/products/sku/k145) and M5Tab5X (SKU: C145-X/K145-X).

## Build

### Fetch Dependencies

```bash
python ./fetch_repos.py
```

## Desktop Build

#### Tool Chains

```bash
sudo apt install build-essential cmake libsdl2-dev
```

#### Build

```bash
mkdir build && cd build
```

```bash
cmake .. && make -j8
```

#### Run

```bash
./desktop/app_desktop_build
```

## IDF Build

#### Tool Chains

Load the [ESP-IDF v5.5.7](https://github.com/espressif/esp-idf/releases/tag/v5.5.7) environment.

The component versions are pinned to the existing dependency set, including
`esp_video 2.5.0`, `esp_ipa 2.4.0`, `esp_cam_sensor 2.6.0`, and `esp_lvgl_port 2.8.0`.
ESP-IDF 6.x is not supported: with the pinned IPA component, camera initialization
on P4 revisions below 3.0 may panic with an illegal instruction
([esp-video-components issue #99](https://github.com/espressif/esp-video-components/issues/99)).

#### Build

```bash
cd platforms/tab5
```

```bash
idf.py build
```

#### Flash

```bash
idf.py flash
```

### Device Build Configuration

Run menuconfig from `platforms/tab5`:

```bash
idf.py menuconfig
```

Then open
`Component config -> Hardware settings -> Chip revision`.

| Hardware | Select ESP32-P4 revisions < 3.0 | CPU | PSRAM |
|---|---|---|---|
| Tab5 with P4 revision < 3.0 | Enable | 360 MHz | 200 MHz |
| Tab5X with P4 revision >= 3.0 | Disable | 400 MHz | 250 MHz |

The default configuration targets Tab5X. For Tab5, enabling the option is the
only change needed: the project then selects Rev v1.0 as the minimum supported
revision, and ESP-IDF switches the CPU and PSRAM to the values above. Keep the
minimum revision at v1.0 or later, because the camera's lens shading and
white-balance correction are only built for those revisions.

The option also places the ESP-Hosted Wi-Fi buffers: PSRAM with a 64-byte L2
cache line on Tab5, which has less internal RAM, and internal RAM with a 128-byte
line on Tab5X. An existing `sdkconfig` keeps its values when you switch boards;
if they do not match, the build stops and names the menuconfig settings to change.

Build separate firmware for the two revision families. ESP-IDF selects the
MIPI DSI PHY reference clock from this revision configuration automatically.
The configuration is saved in the project's `sdkconfig`. The defaults use Size
(`-Os`) optimization.

#### ESP32-C6 Coprocessor

Wi-Fi runs on the on-board ESP32-C6 through ESP-Hosted, and the host side uses
`esp_hosted` 2.12.12. If the C6 still runs older ESP-Hosted firmware, the boot
log reports a version mismatch such as `Co-proc [0.0.0]`. Update the C6 to the
matching ESP-Hosted slave firmware to clear it. The merged image for the C6
(ESP-Hosted 2.12.12, SDIO, written at offset 0x0) and its flash command are in
`platforms/tab5/wifi_c6_fw`.

## Acknowledgments

This project references the following open-source libraries and resources:

- https://github.com/lvgl/lvgl
- https://www.heroui.com
- https://github.com/Forairaaaaa/smooth_ui_toolkit
- https://github.com/Forairaaaaa/mooncake
- https://github.com/Forairaaaaa/mooncake_log
- https://github.com/alexreinert/piVCCU/blob/master/kernel/rtc-rx8130.c
- https://components.espressif.com/components/espressif/esp_cam_sensor
- https://components.espressif.com/components/espressif/esp_ipa
- https://components.espressif.com/components/espressif/esp_sccb_intf
- https://components.espressif.com/components/espressif/esp_video
- https://components.espressif.com/components/espressif/esp_lvgl_port
- https://github.com/jarzebski/Arduino-INA226
- https://github.com/boschsensortec/BMI270_SensorAPI
