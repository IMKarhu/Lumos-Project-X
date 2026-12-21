add_executable(game
    main.cpp
    application.cpp
    application.h
    gamecomponents.h
    gameplaysystems.h
    gameplaysystems.cpp
    collisiongrid.h
    collisiongrid.cpp
    pathfinding.h
    pathfinding.cpp
    heapcount.cpp
)

target_link_libraries(game
    PRIVATE Lumos::Core
)

if(LUMOS_EDITOR)
    target_link_libraries(game PRIVATE Lumos::Editor)
endif()

