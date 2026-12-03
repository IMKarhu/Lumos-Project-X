#pragma once
#include "engine/game.h"
#include "engine/engine.h"
#include "ecs/ecs.h"
#include "collisiongrid.h"
#ifdef LUMOS_EDITOR
#include "editoroverlay.h"
#endif

class Application : public Lumos::Game
{
public:
    Application();
    ~Application() override;
    void initEngine();
    void run();
    void fixedUpdate(float dt) override;
    void update(float dt, float alpha) override;
    Ecs& world() override;

private:
    Lumos::LumosEngine m_engine;
#ifdef LUMOS_EDITOR
    std::unique_ptr<Lumos::Editor::EditorOverlay> m_editor;
#endif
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
