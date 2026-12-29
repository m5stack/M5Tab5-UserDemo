# M5Tab5 User Demo

User demo source code of [M5Tab5](https://docs.m5stack.com/en/products/sku/k145) and M5Tab5X (SKU: C145-X/K145-X).

**[Open the Live Demo](https://m5stack.github.io/M5Tab5-UserDemo/)** to try
both models in your browser with simulated peripherals.

## Build

The firmware, web demo, and desktop simulator share the same [application](app/).
Run this once from the repository root with Python 3 and Git to fetch
the [pinned MooncakeUI version](repos.json).

```bash
python3 fetch_repos.py
```

### Firmware

Load the [ESP-IDF v5.5.7](https://github.com/espressif/esp-idf/releases/tag/v5.5.7) environment.
ESP-IDF 6.x is unsupported due to a
[camera initialization issue](https://github.com/espressif/esp-video-components/issues/99).

Run the commands for your board from the repository root. Each build directory
has its own `sdkconfig`, so switching boards leaves the other configuration intact.

**Original Tab5** (ESP32-P4 rev. 1.x, 360 MHz CPU, 200 MHz PSRAM)

```bash
cd platforms/tab5
idf.py -B build-tab5 -D SDKCONFIG=build-tab5/sdkconfig \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.tab5" build
idf.py -B build-tab5 flash
```

**Tab5X** (default, minimum ESP32-P4 rev. 3.1, 400 MHz CPU, 250 MHz PSRAM)

```bash
cd platforms/tab5
idf.py -B build-tab5x -D SDKCONFIG=build-tab5x/sdkconfig build
idf.py -B build-tab5x flash
```

Use the same `-B` directory for `menuconfig` and `flash`. After `fullclean`,
repeat the full build command above to recreate that board's `sdkconfig`.

The [Tab5 defaults](platforms/tab5/sdkconfig.defaults.tab5) select the chip
revision before ESP-IDF generates `sdkconfig`. Changing only the revision in
`menuconfig` can retain Tab5X settings. Tab5 needs ESP-Hosted buffers in PSRAM
and 64-byte L2 cache lines. Keep the CPU at 360 MHz on Tab5 because forcing
400 MHz on rev. 1.x triggers a [startup assertion](https://github.com/espressif/esp-idf/blob/v5.5.7/components/esp_system/port/soc/esp32p4/clk.c#L161-L164)
in ESP-IDF v5.5.7.

If Wi-Fi reports a coprocessor version mismatch, update the ESP32-C6 with
the bundled [ESP-Hosted 2.12.12 firmware](platforms/tab5/wifi_c6_fw/).

### Web

Requires Bash, CMake 3.21+, and Ninja. The first build installs Emscripten
under `.cache/`.

```bash
./platforms/web/build.sh
python3 -m http.server 8125 --bind 127.0.0.1 --directory build/web/site
```

Open the [web demo](http://127.0.0.1:8125/) and use the dots or arrow keys
to switch between Tab5 and Tab5X.

To publish, select **GitHub Actions** under **Settings → Pages** and manually
run the [Deploy Web demo to GitHub Pages workflow](.github/workflows/pages.yml).

#### Standalone (optional)

For development, build the Canvas 2D previews without WebGL or the device frame.

```bash
./platforms/web/build.sh standalone
python3 -m http.server 8126 --bind 127.0.0.1 --directory build/web/standalone
```

Open [Tab5](http://127.0.0.1:8126/tab5/) or [Tab5X](http://127.0.0.1:8126/tab5x/).
Append `tab5` or `tab5x` to the build command to build just that model.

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

<details>
<summary>Browser tests with Playwright</summary>

Start the [web demo and standalone servers](#web) and run the tests in
another terminal at the repository root.

```bash
(
  source .cache/emsdk/emsdk_env.sh
  export PATH="$(dirname "$EMSDK_NODE"):$PATH"
  export npm_config_cache="$PWD/.cache/web/npm" NODE_PATH="$PWD/.cache/web/node_modules"
  export PLAYWRIGHT_BROWSERS_PATH="$PWD/.cache/web/browsers"
  npm install --prefix .cache/web --no-save --ignore-scripts playwright-core@1.64.1
  if [ "$(uname)" = Darwin ]; then
    export PLAYWRIGHT_CHANNEL=chromium
    node .cache/web/node_modules/playwright-core/cli.js install chromium --no-shell
  else
    node .cache/web/node_modules/playwright-core/cli.js install chromium --only-shell
  fi
  node tests/web/site.cjs
  node tests/web/standalone.cjs
)
```

</details>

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
