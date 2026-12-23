# ECS benchmarks (ecs_bench), memory footprint (ecs_memory) and correctness tests (ecs_tests). The ECS is header-only
# apart from its arena, so these only need arena.cpp, the core include directory and glm: no Vulkan, shaders or
# other engine libraries.
# Build with -DCMAKE_BUILD_TYPE=Release, unoptimized numbers are meaningless.

foreach(BENCH_TARGET ecs_bench ecs_tests ecs_memory)
    add_executable(${BENCH_TARGET} ${BENCH_TARGET}.cpp benchharness.h ${CMAKE_SOURCE_DIR}/src/core/memory/arena.cpp)
    target_include_directories(${BENCH_TARGET} PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
    target_link_libraries(${BENCH_TARGET} PRIVATE glm)
    target_compile_features(${BENCH_TARGET} PRIVATE cxx_std_23)
endforeach()

# the game's counting operator new, to check that the ECS makes no heap allocations
target_sources(ecs_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/game/heapcount.cpp)
target_sources(ecs_memory PRIVATE ${CMAKE_SOURCE_DIR}/src/game/heapcount.cpp)

add_test(NAME ecs_tests COMMAND ecs_tests)

# Allocator tests. arena.cpp is compiled in directly so the test needs neither lumos_core nor Vulkan;
# once the memory code is its own lumos_memory library, link that instead.
add_executable(memory_tests memory_tests.cpp ${CMAKE_SOURCE_DIR}/src/core/memory/arena.cpp)
target_include_directories(memory_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/core)
target_compile_features(memory_tests PRIVATE cxx_std_23)
add_test(NAME memory_tests COMMAND memory_tests)
