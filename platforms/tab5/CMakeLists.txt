cmake_minimum_required(VERSION 3.21)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

set(EXTRA_COMPONENT_DIRS
    "../../dependencies/mooncake-ui"
)

project(m5stack_tab5)

# Hot paths for locating and compositing changed RGB565 strips.
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies/mooncake-ui/src/render/dirty_tracker.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies/mooncake-ui/src/render/software_rasterizer.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies/mooncake-ui/src/render/compositor.cc"
    DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies/mooncake-ui"
    PROPERTIES COMPILE_OPTIONS "-O3")
