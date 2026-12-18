# M5Tab5 User Demo

User demo source code of [M5Tab5](https://docs.m5stack.com/en/products/sku/k145) and M5Tab5X (SKU: C145-X/K145-X).

## Build

The firmware and desktop simulator share the same [application](app/).
Run this once from the repository root with Python 3 and Git to fetch
the [pinned MooncakeUI version](repos.json).

```bash
python3 fetch_repos.py
```

### Firmware

Load the [ESP-IDF v5.5.7](https://github.com/espressif/esp-idf/releases/tag/v5.5.7) environment.
ESP-IDF 6.x is unsupported due to a
[camera initialization issue](https://github.com/espressif/esp-video-components/issues/99).

Build separate firmware for each board with a fresh `sdkconfig`. In
`idf.py menuconfig`, go to **Component config → Hardware settings → Chip revision**.

| Board | Select ESP32-P4 revisions < 3.0 | CPU | PSRAM |
| --- | --- | --- | --- |
| Tab5X (default) | Disabled | 400 MHz | 250 MHz |
| Tab5 | Enabled, minimum revision v1.0 | 360 MHz | 200 MHz |

```bash
cd platforms/tab5
idf.py menuconfig
idf.py build
idf.py flash
```

If Wi-Fi reports a coprocessor version mismatch, update the ESP32-C6 with
the bundled [ESP-Hosted 2.12.12 firmware](platforms/tab5/wifi_c6_fw/).

### Desktop simulator

Requires CMake 3.21+, a C++20 compiler, and SDL2. Install FFmpeg to include
the demo music.

```bash
cmake -S . -B build/tab5x
cmake --build build/tab5x --target app_desktop_build -j8
./build/tab5x/desktop/app_desktop_build
```

For Tab5, use `build/tab5` throughout and add `-DTAB5_BOARD_TAB5X=OFF` to
the first command.

## Tests

Run the headless tests for startup, card interactions, rhythm game replay,
camera capture and display transfers with the desktop dependencies.

```bash
cmake -S tests -B build/tests -DCMAKE_BUILD_TYPE=Release
cmake --build build/tests -j8
ctest --test-dir build/tests --output-on-failure
```

## Acknowledgments

- [The Apple Doesn't Fall Far From the Tree](https://www.raphaelsalaja.com/work/apple) by Raphael Salaja
- [Phigros](https://play.google.com/store/apps/details?id=com.PigeonGames.Phigros) by Pigeon Games
- [HeroUI v2](https://v2.heroui.com/)
- [MooncakeUI](https://github.com/Forairaaaaa/mooncake-ui)
- [RX8130](https://github.com/alexreinert/piVCCU/blob/master/kernel/rtc-rx8130.c)
- [INA226](https://github.com/jarzebski/Arduino-INA226)
- [BMI270](https://github.com/boschsensortec/BMI270_SensorAPI)
- [esp_cam_sensor](https://components.espressif.com/components/espressif/esp_cam_sensor)
- [esp_ipa](https://components.espressif.com/components/espressif/esp_ipa)
- [esp_sccb_intf](https://components.espressif.com/components/espressif/esp_sccb_intf)
- [esp_video](https://components.espressif.com/components/espressif/esp_video)
