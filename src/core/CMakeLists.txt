project(LumosCore VERSION 0.1.0 LANGUAGES CXX)

add_library(lumos_core STATIC)
add_library(Lumos::Core ALIAS lumos_core)

target_compile_features(lumos_core PUBLIC cxx_std_23)

target_compile_definitions(lumos_core PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

target_include_directories(lumos_core
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

find_package(Vulkan REQUIRED)
find_package(slang REQUIRED)

add_subdirectory(engine)
add_subdirectory(resources)
add_subdirectory(ecs)
add_subdirectory(windowing)
add_subdirectory(renderer)
