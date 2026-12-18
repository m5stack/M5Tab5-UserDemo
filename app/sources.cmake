set(TAB5_APP_SRCS
    app.cpp
    graphics/backdrop.cpp
    graphics/card_warp.cpp
    graphics/entrance.cpp
    graphics/snapshot.cpp
    widgets/ball_box.cpp
    widgets/overlay.cpp
    widgets/scroll.cpp
    widgets/skeleton.cpp
    views/boot.cpp
    views/home/clock.cpp
    views/home/presenter.cpp
    views/home/view.cpp
    views/home/switches.cpp
    views/magic/game.cpp
    views/magic/stage.cpp
    views/magic/view.cpp
    views/panels/panel.cpp
    views/panels/audio/microphone.cpp
    views/panels/audio/music.cpp
    views/panels/media/camera.cpp
    views/panels/media/sd_card.cpp
    views/panels/ports/gpio.cpp
    views/panels/ports/i2c.cpp
    views/panels/ports/rs485.cpp
    views/panels/system/chip.cpp
    views/panels/system/imu.cpp
    views/panels/system/power.cpp
    views/panels/system/rtc.cpp
)
set(TAB5_SERVICE_SRCS
    audio/tones.cpp
    hal/hal.cpp
)
list(TRANSFORM TAB5_APP_SRCS PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
list(TRANSFORM TAB5_SERVICE_SRCS PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
set(APP_LAYER_SRCS ${TAB5_APP_SRCS} ${TAB5_SERVICE_SRCS})
