include("${CMAKE_CURRENT_LIST_DIR}/../../../app/sources.cmake")
# Both P4 revisions use the device compositor. Desktop and Web keep the floating-point reference.
list(FILTER APP_LAYER_SRCS EXCLUDE REGEX "/graphics/backdrop[.]cpp$")
set(MY_HAL_SRCS
    hal/components/hal_audio.cpp
    hal/components/hal_camera.cpp
    hal/components/hal_imu.cpp
    hal/components/hal_power.cpp
    hal/components/hal_rs485.cpp
    hal/components/hal_usb.cpp
    hal/components/hal_wifi.cpp
    hal/hal_esp32.cpp
    hal/settings.cpp
    display/backdrop.cpp
    display/card_warp.cpp
    display/dsi_display.cpp
    display/gaussian.cpp
    display/shadow.cpp
    display/warp_rows.cpp
    input/device.cpp
    hal/utils/rx8130/rx8130.cpp
)

idf_component_register(
    SRCS "app_main.cpp" ${APP_LAYER_SRCS} ${MY_HAL_SRCS}
    INCLUDE_DIRS "." ../../../app
    EMBED_TXTFILES
        "../audio/canon_in_d.mp3"
        "../audio/startup_sfx.mp3"
        "../audio/shutdown_sfx.mp3"
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_20)

# Board variant for the app layer (see app/hal/board_variant.h). ESP32-P4 rev < 3.0 means Tab5,
# rev >= 3.0 means Tab5X; the chip revision range in menuconfig is the single source of truth.
include("${CMAKE_CURRENT_LIST_DIR}/../../../app/assets/images.cmake")
if(CONFIG_ESP32P4_SELECTS_REV_LESS_V3)
    set(tab5x 0)
else()
    set(tab5x 1)
endif()
tab5_embed_images(${COMPONENT_LIB} "${tab5x}")
target_compile_definitions(${COMPONENT_LIB} PRIVATE TAB5_BOARD_TAB5X=${tab5x} TAB5_DEVICE_DISPLAY=1)

set(shadow_table "${CMAKE_CURRENT_BINARY_DIR}/shadow_table.inc")
set(shadow_script "${CMAKE_CURRENT_LIST_DIR}/../../../tools/bake_shadow.py")
add_custom_command(OUTPUT "${shadow_table}"
    COMMAND "${PYTHON}" "${shadow_script}" "${shadow_table}"
    DEPENDS "${shadow_script}"
    VERBATIM)
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set_source_files_properties(display/shadow.cpp PROPERTIES OBJECT_DEPENDS "${shadow_table}")
set_source_files_properties(
    "${CMAKE_CURRENT_LIST_DIR}/../../../app/graphics/card_warp.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../../app/graphics/entrance.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../../app/views/magic/stage.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../../app/views/magic/view.cpp"
    display/dsi_display.cpp
    display/backdrop.cpp display/card_warp.cpp display/gaussian.cpp display/shadow.cpp display/warp_rows.cpp
    PROPERTIES COMPILE_OPTIONS "-O3")

# ESP-Hosted buffer placement must match the board (see main/Kconfig.projbuild). An existing
# sdkconfig keeps these values when the chip revision range is switched, so check them here
# instead of building firmware that fails at runtime.
if(CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM AND CONFIG_CACHE_L2_CACHE_LINE_SIZE GREATER 64)
    message(FATAL_ERROR
        "ESP-Hosted buffers in PSRAM need a 64-byte L2 cache line; with "
        "${CONFIG_CACHE_L2_CACHE_LINE_SIZE} bytes SDIO writes fail and the host restarts. "
        "Use the build command for your board in README.md or set 'L2 cache line size' to 64 Bytes.")
endif()
if(CONFIG_ESP32P4_SELECTS_REV_LESS_V3 AND NOT CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM)
    message(FATAL_ERROR
        "Tab5 (ESP32-P4 revision < 3.0) has too little internal RAM for the ESP-Hosted buffers. "
        "Use the Tab5 build command in README.md for a separate sdkconfig, or enable "
        "'Prefer SPIRAM for transport buffer allocations' and set 'L2 cache line size' to 64 Bytes.")
endif()
