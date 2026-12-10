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
    Ecs& world() override;

private:
    Lumos::LumosEngine& m_engine;
    Ecs m_ecs;
    static constexpr int s_platformhalfsize = 12;
    CollisionGrid m_collisiongrid{{-s_platformhalfsize, -s_platformhalfsize},
                                  {2 * s_platformhalfsize + 1, 2 * s_platformhalfsize + 1}};
    bool m_showcollision = false;
    float m_enemyrespawntimer = 0.0f;
    uint64_t m_framecount = 0;
    uint64_t m_lastfpsframe = 0;
    float m_fpstime = 0.0f;
};
