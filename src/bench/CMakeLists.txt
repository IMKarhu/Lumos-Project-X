# ECS benchmarks (ecs_bench), memory footprint (ecs_memory) and correctness tests (ecs_tests). The ECS is header-only, so these only need the
# core include directory and glm: no Vulkan, shaders or other engine libraries.
# Build with -DCMAKE_BUILD_TYPE=Release, unoptimized numbers are meaningless.

foreach(BENCH_TARGET ecs_bench ecs_tests ecs_memory)
    add_executable(${BENCH_TARGET} ${BENCH_TARGET}.cpp benchharness.h)
    target_include_directories(${BENCH_TARGET} PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
    target_link_libraries(${BENCH_TARGET} PRIVATE glm)
    target_compile_features(${BENCH_TARGET} PRIVATE cxx_std_23)
endforeach()

add_test(NAME ecs_tests COMMAND ecs_tests)
