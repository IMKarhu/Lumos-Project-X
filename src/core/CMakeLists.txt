project(LumosCore VERSION 0.1.0 LANGUAGES CXX)

add_library(lumos_core STATIC types.h)
add_library(Lumos::Core ALIAS lumos_core)

target_compile_features(lumos_core PUBLIC cxx_std_23)

target_compile_definitions(lumos_core PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

# absolute paths so assets and shaders load no matter which directory the game is started from
target_compile_definitions(lumos_core
    PUBLIC
        LUMOS_ASSET_DIR="${CMAKE_SOURCE_DIR}"
    PRIVATE
        LUMOS_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders" # must match SHADERS_DIR in renderer/CMakeLists.txt
)

target_include_directories(lumos_core
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

find_package(Vulkan REQUIRED)

add_subdirectory(memory)
add_subdirectory(engine)
add_subdirectory(resources)
add_subdirectory(ecs)
add_subdirectory(windowing)
add_subdirectory(renderer)
