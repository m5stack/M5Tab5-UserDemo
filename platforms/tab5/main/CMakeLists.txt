file(GLOB_RECURSE APP_LAYER_SRCS
    ../../../app/*.c
    ../../../app/*.cc
    ../../../app/*.cpp
)

file(GLOB_RECURSE MY_HAL_SRCS
    ./hal/*.c
    ./hal/*.cc
    ./hal/*.cpp
)

idf_component_register(
    SRCS "app_main.cpp" ${APP_LAYER_SRCS} ${MY_HAL_SRCS}
    INCLUDE_DIRS "." ../../../app
    EMBED_TXTFILES
        "../audio/canon_in_d.mp3"
        "../audio/startup_sfx.mp3"
        "../audio/shutdown_sfx.mp3"
)

# Board variant for the app layer (see app/hal/board_variant.h). ESP32-P4 rev < 3.0 means Tab5,
# rev >= 3.0 means Tab5X; the chip revision range in menuconfig is the single source of truth.
if(CONFIG_ESP32P4_SELECTS_REV_LESS_V3)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TAB5_BOARD_TAB5X=0)
else()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TAB5_BOARD_TAB5X=1)
endif()

# ESP-Hosted buffer placement must match the board (see main/Kconfig.projbuild). An existing
# sdkconfig keeps these values when the chip revision range is switched, so check them here
# instead of building firmware that fails at runtime.
if(CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM AND CONFIG_CACHE_L2_CACHE_LINE_SIZE GREATER 64)
    message(FATAL_ERROR
        "ESP-Hosted buffers in PSRAM need a 64-byte L2 cache line; with "
        "${CONFIG_CACHE_L2_CACHE_LINE_SIZE} bytes SDIO writes fail and the host restarts. "
        "In menuconfig set 'L2 cache line size' to 64 Bytes, or disable "
        "'Prefer SPIRAM for transport buffer allocations'.")
endif()
if(CONFIG_ESP32P4_SELECTS_REV_LESS_V3 AND NOT CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM)
    message(FATAL_ERROR
        "Tab5 (ESP32-P4 revision < 3.0) has too little internal RAM for the ESP-Hosted buffers. "
        "In menuconfig enable 'Prefer SPIRAM for transport buffer allocations' and set "
        "'L2 cache line size' to 64 Bytes.")
endif()
