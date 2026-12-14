project(LumosEditor VERSION 0.1.0 LANGUAGES CXX)

add_library(lumos_editor STATIC)
add_library(Lumos::Editor ALIAS lumos_editor)

target_sources(lumos_editor
    PRIVATE
        editoroverlay.h
        editoroverlay.cpp
        editorbenchmark.h
        editorbenchmark.cpp
)

target_include_directories(lumos_editor
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

target_link_libraries(lumos_editor PUBLIC Lumos::Core imgui)
target_compile_definitions(lumos_editor PUBLIC LUMOS_EDITOR)
