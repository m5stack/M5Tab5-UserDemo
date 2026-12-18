function(tab5_embed_images target use_tab5x)
    if(use_tab5x)
        set(board tab5x)
    else()
        set(board tab5)
    endif()
    set(root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../..")
    set(images "${root}/app/assets/images")
    file(GLOB files CONFIGURE_DEPENDS
        "${images}/common/*.rgb565" "${images}/common/*.argb8888"
        "${images}/${board}/*.rgb565" "${images}/${board}/*.argb8888")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/images_${board}.cpp")
    set(embed "${root}/tools/embed_images.py")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_custom_command(OUTPUT "${output}"
        COMMAND "${Python3_EXECUTABLE}" "${embed}" "${output}" ${files}
        DEPENDS "${embed}" ${files}
        VERBATIM)
    target_sources(${target} PRIVATE "${output}")
    target_include_directories(${target} PRIVATE "${root}/dependencies/mooncake-ui/include")
endfunction()
