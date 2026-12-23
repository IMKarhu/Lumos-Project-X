#pragma once
#include "engine/iapplication.h"
#include "ecs/ecs.h"
#include "collisiongrid.h"

namespace Lumos
{
    class LumosEngine;
}
class Application : public Lumos::IApplication
{
public:
    explicit Application(Lumos::LumosEngine& engine);
    ~Application() override;
    void init();
    void fixedUpdate(float dt) override;
    void update(float dt, float alpha) override;
    Lumos::World::Ecs& world() override;

private:
    Lumos::LumosEngine& m_engine;
    Lumos::World::Ecs m_ecs;
    static constexpr int s_platformhalfsize = 40;
    CollisionGrid m_collisiongrid{{-s_platformhalfsize, -s_platformhalfsize},
                                  {2 * s_platformhalfsize + 1, 2 * s_platformhalfsize + 1}};
    bool m_showcollision = false;
    float m_enemyrespawntimer = 0.0f;
};
