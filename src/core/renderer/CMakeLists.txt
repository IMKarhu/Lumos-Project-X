target_sources(lumos_core
    PRIVATE
        errorcheck.h
        renderer.h
        renderer.cpp
        swapchain.h
        swapchain.cpp
        device.h
        device.cpp
        pipeline.h
        pipeline.cpp
        pipelinebuilder.h
        pipelinebuilder.cpp
        buffer.h
        buffer.cpp
        image.h
        image.cpp
        sampler.h
        sampler.cpp
        primitives.h
        debugdraw.h
        debugdraw.cpp
        vkunique.h
        vkunique.cpp
        renderstats.h
        gputimer.h
        gputimer.cpp
        devicememory.h
        devicememory.cpp
        memorystats.h
)


target_link_libraries(lumos_core
    PUBLIC glm
    PUBLIC Vulkan::Vulkan
    PRIVATE ktx
)

find_program(SLANGC_EXECUTABLE slangc HINTS $ENV{VULKAN_SDK}/bin REQUIRED)
function(add_slang_shader_target TARGET)
    cmake_parse_arguments("SHADER" "" "" "SOURCES;INCLUDES" ${ARGN})
    if (NOT SHADER_SOURCES)
        message(FATAL_ERROR "add_slang_shader_target(${TARGET}) requires SOURCES")
    endif()

    set(SHADERS_DIR "${CMAKE_BINARY_DIR}/shaders")
    set(ENTRY_POINTS -entry vertMain -entry fragMain)
    file(MAKE_DIRECTORY "${SHADERS_DIR}")

    set(SHADER_OUTPUTS)
    
    foreach(SHADER_SOURCE IN LISTS SHADER_SOURCES)
        get_filename_component(SHADER_NAME "${SHADER_SOURCE}" NAME_WE)
        set(SHADER_OUTPUT "${SHADERS_DIR}/${SHADER_NAME}.spv")
        add_custom_command(
            OUTPUT "${SHADER_OUTPUT}"
            COMMAND "${SLANGC_EXECUTABLE}" ${SHADER_SOURCE} -target spirv -profile spirv_1_4 -emit-spirv-directly
            -fvk-use-entrypoint-name ${ENTRY_POINTS} -o "${SHADER_OUTPUT}"
            DEPENDS "${SHADER_SOURCE}" ${SHADER_INCLUDES}
            COMMENT "Compiling ${SHADER_NAME}.slang"
            VERBATIM
        )
        list(APPEND SHADER_OUTPUTS "${SHADER_OUTPUT}")
    endforeach()
    add_custom_target(${TARGET} DEPENDS ${SHADER_OUTPUTS})
endfunction()

add_slang_shader_target(compile_shaders
    SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/presentation.slang
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/cube.slang
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/debug.slang
    INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/camera.slang
)
add_dependencies(lumos_core compile_shaders)
