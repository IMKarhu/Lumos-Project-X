#pragma once
#include "engine/engine.h"
#include "ecs/ecs.h"
#include "collisiongrid.h"

class Application
{
public:
    Application();
    void initEngine();
    void run();
private:
    Lumos::LumosEngine m_engine;
    Ecs m_ecs;
    CollisionGrid m_collisiongrid{{-5, -5}, {11, 11}};
    bool m_showcollision = false;
    float m_enemyrespawntimer = 0.0f;
};
