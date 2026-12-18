find_package(SDL2 REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenMP QUIET COMPONENTS CXX)

tab5_add_simulator(app_desktop_build "${TAB5_BOARD_TAB5X}"
    platforms/desktop/main.cpp
    platforms/desktop/hal/hal_desktop.cpp
    platforms/desktop/hal/components/hal_audio.cpp
    platforms/desktop/sdl_display.cpp
)
target_compile_definitions(app_desktop_build PRIVATE PLATFORM_BUILD_DESKTOP)
target_link_libraries(app_desktop_build PRIVATE SDL2::SDL2 Threads::Threads)
set_target_properties(app_desktop_build PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/desktop"
)
if(OpenMP_CXX_FOUND)
    target_link_libraries(app_desktop_build PRIVATE OpenMP::OpenMP_CXX)
endif()
