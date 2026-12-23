target_sources(lumos_core
    PRIVATE
        events.h
        window.cpp
        window.h
        input.h
        input.cpp
)

target_link_libraries(lumos_core
    PUBLIC glfw glm
)
