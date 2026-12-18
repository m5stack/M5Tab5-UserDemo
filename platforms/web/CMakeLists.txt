if(CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(site "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
elseif(TAB5_WEB_STANDALONE)
    set(site "${CMAKE_BINARY_DIR}/standalone")
else()
    set(site "${CMAKE_BINARY_DIR}/site")
endif()
set(bundle "${CMAKE_CURRENT_LIST_DIR}/bundle.cmake")

function(tab5_add_web_board board use_tab5x)
    set(target web_${board})
    tab5_add_simulator(${target} "${use_tab5x}" platforms/web/main.cpp)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${site}/${board}" OUTPUT_NAME app SUFFIX ".js")
    target_link_libraries(${target} PRIVATE mcui_wasm)
    target_compile_options(${target} PRIVATE -msimd128)
    target_link_options(${target} PRIVATE
        -msimd128
        -sENVIRONMENT=web
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sINITIAL_MEMORY=32MB
        -sSTACK_SIZE=1MB
        -sALLOW_MEMORY_GROWTH=1
    )

    if(NOT TAB5_WEB_STANDALONE)
        target_sources(${target} PRIVATE platforms/web/webgl.cpp platforms/web/popup.cpp)
        target_link_libraries(${target} PRIVATE mcui_gles)
        target_compile_definitions(${target} PRIVATE TAB5_WEBGL=1)
        target_link_options(${target} PRIVATE -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2)
    endif()
endfunction()

tab5_add_web_board(tab5 OFF)
tab5_add_web_board(tab5x ON)

# Package after linking so the asset URLs match the actual JS and WASM files.
if(TAB5_WEB_STANDALONE)
    foreach(board IN ITEMS tab5 tab5x)
        add_custom_target(standalone_${board}
            COMMAND "${CMAKE_COMMAND}" "-Dsite=${site}/${board}" "-Dboard=${board}" -P "${bundle}"
            DEPENDS web_${board}
            VERBATIM)
    endforeach()
    add_custom_target(app_web_build ALL DEPENDS standalone_tab5 standalone_tab5x)
else()
    add_custom_target(app_web_build ALL
        COMMAND "${CMAKE_COMMAND}" "-Dsite=${site}" -P "${bundle}"
        DEPENDS web_tab5 web_tab5x
        VERBATIM)
endif()
