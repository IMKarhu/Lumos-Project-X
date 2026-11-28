add_executable(game
    main.cpp
    application.cpp
    application.h
    gamecomponents.h
    gameplaysystems.h
    gameplaysystems.cpp
)

target_link_libraries(game
    PUBLIC Lumos::Core)
