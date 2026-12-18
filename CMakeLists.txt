cmake_minimum_required(VERSION 3.21)
project(M5Tab5UserDemo LANGUAGES C CXX)

set(MCUI_ENABLE_KIT ON)
option(TAB5_BOARD_TAB5X "Build the Tab5X desktop layout" ON)
add_subdirectory(dependencies/mooncake-ui)
include(app/sources.cmake)
include(app/assets/images.cmake)

function(tab5_add_simulator target use_tab5x)
    add_executable(${target} ${ARGN} platforms/common/card_warp.cpp platforms/common/simulated_hal.cpp ${APP_LAYER_SRCS})
    tab5_embed_images(${target} "${use_tab5x}")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE TAB5_BOARD_TAB5X=$<BOOL:${use_tab5x}>)
    target_include_directories(${target} PRIVATE app platforms)
    target_link_libraries(${target} PRIVATE mcui::kit)
endfunction()

include(platforms/desktop/CMakeLists.txt)
