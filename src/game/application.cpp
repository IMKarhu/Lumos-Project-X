#include "application.h"
#include "resources/textureatlas.h"
#include "gamecomponents.h"
#include "gameplaysystems.h"

Application::Application()
{
}

void Application::initEngine()
{
    m_engine.initEngine(1280, 720, "LumosEngine test");
    auto atlas = m_engine.resourceManager()->getResource<Lumos::TextureAtlas>("testsprite");
    auto cam = m_ecs.createEntity("cameraEntity");
    Lumos::Transform cameratransform;
    Lumos::Camera camera;
    cameratransform.position = {0.0f, 0.0f};
    cameratransform.size = {640, 320};
    camera.rotation = 1.0f;
    camera.zoom = 1.0f;

    // test: perspective camera looking at the origin from a fixed angle
    camera.cameratype = Lumos::CameraType::Perspective;
    camera.target = {0.0f, 0.0f, 0.0f};
    camera.distance = 25.0f;
    camera.pitch = 55.0f;
    camera.yaw = 45.0f;
    m_ecs.addComponent(cam, cameratransform);
    m_ecs.addComponent(cam, camera);
    m_ecs.addComponent(cam, CameraFollow{});
    auto ent = m_ecs.createEntity("entity1");
    Lumos::Transform transform;
    Lumos::Sprite sprite;
    transform.position = {0.0f, 0.0f};
    transform.size = {10.0f, 10.0f};
    transform.rotation = 0.0f;
    sprite.color = {1.0f, 0.0f, 0.0f, 1.0f};
    sprite.uvrect = atlas->uv("floor2");
    m_ecs.addComponent(ent, transform);

    //test: sprite disabled, it would stand as a big red card in the middle of the cubes
    // m_ecs.addComponent(ent, sprite);

    //test temporary scene: checkerboard floor, a few walls and a "witch" block
    for (int z = -5; z <= 5; ++z) {
        for (int x = -5; x <= 5; ++x) {
            auto tile = m_ecs.createEntity("floor");
            Lumos::Transform3D t;
            t.position = {static_cast<float>(x), -0.05f, static_cast<float>(z)};
            t.scale = {0.98f, 0.1f, 0.98f};
            Lumos::CubeMesh mesh;
            const bool dark = (x + z) % 2 == 0;
            mesh.color = dark ? glm::vec4{0.25f, 0.24f, 0.28f, 1.0f} : glm::vec4{0.35f, 0.34f, 0.38f, 1.0f};
            m_ecs.addComponent(tile, t);
            m_ecs.addComponent(tile, mesh);
        }
    }
    const glm::ivec2 walls[] = { {-5, -5}, {-4, -5}, {-3, -5}, {-5, -4}, {-5, -3}, {3, 2}, {3, 3}, {2, 3} };
    for (const auto& w : walls) {
        auto wall = m_ecs.createEntity("wall");
        Lumos::Transform3D t;
        t.position = {static_cast<float>(w.x), 1.0f, static_cast<float>(w.y)};
        t.scale = {1.0f, 2.0f, 1.0f};
        m_ecs.addComponent(wall, t);
        m_ecs.addComponent(wall, Lumos::CubeMesh{{0.55f, 0.50f, 0.45f, 1.0f}});
        m_collisiongrid.setSolid(w, true);
    }
    auto witch = m_ecs.createEntity("witch");
    Lumos::Transform3D wt;
    wt.position = {0.0f, 0.6f, 0.0f};
    wt.scale = {0.6f, 1.2f, 0.6f};
    wt.rotation = {0.0f, 30.0f, 0.0f};
    m_ecs.addComponent(witch, wt);
    const glm::vec4 witchcolor{0.55f, 0.25f, 0.75f, 1.0f};
    m_ecs.addComponent(witch, Lumos::CubeMesh{witchcolor});
    m_ecs.addComponent(witch, BaseColor{witchcolor});
    m_ecs.addComponent(witch, PlayerController{});
    m_ecs.addComponent(witch, CircleCollider{0.3f});
    m_ecs.addComponent(witch, Health{});

    spawnMeleeEnemy(m_ecs, {4.0f, 0.45f, -4.0f});
}

void Application::run()
{
    m_engine.run();

    uint64_t framecount = 0;
    uint64_t lastfpsframe = 0;
    double timeaccumulator = 0.0;

    while(m_engine.running())
    {
        m_engine.processEvents();
        const double delta = m_engine.deltatime();
        framecount++;
        timeaccumulator += delta;

        if (timeaccumulator >= 1.0f) {
            const uint64_t framessincelastupdate = framecount - lastfpsframe;
            const double fps = framessincelastupdate / timeaccumulator;
            const double avgms = (timeaccumulator / framessincelastupdate) * 1000.0;
            m_engine.setTitle(std::format("Lumos engine test. Fps: {:.5} | avg Ms: {:.2f}", fps, avgms));
            timeaccumulator = 0.0;
            lastfpsframe = framecount;
        }

        const auto& input = m_engine.input();
        if (input.keyPressed(GLFW_KEY_ESCAPE)) {
            m_engine.window()->setWindowShouldClose(true);
        }

        m_engine.update(delta);
        const float dt = static_cast<float>(delta);

        const glm::vec3 aimpoint = mouseAimPoint(m_ecs, input, *m_engine.window(), 0.6f);
        updatePlayer(m_ecs, input, m_collisiongrid, aimpoint, dt);
        updateProjectiles(m_ecs, m_collisiongrid, dt);
        updateEnemies(m_ecs, m_collisiongrid, dt);
        updateHealth(m_ecs, dt);
        updateVisuals(m_ecs);
        updateCameraFollow(m_ecs, input, dt);

        // test loop: a new enemy appears 2 s after the last one dies, alternating corners
        if (enemyCount(m_ecs) == 0) {
            m_enemyrespawntimer += dt;
            if (m_enemyrespawntimer >= 2.0f) {
                m_enemyrespawntimer = 0.0f;
                static bool otherside = false;
                otherside = !otherside;
                spawnMeleeEnemy(m_ecs, otherside ? glm::vec3{-4.0f, 0.45f, 4.0f} : glm::vec3{4.0f, 0.45f, -4.0f});
            }
        }

        drawHud(m_ecs, aimpoint, m_engine.debugDraw());
        if (input.keyPressed(GLFW_KEY_F1)) {
            m_showcollision = !m_showcollision;
        }
        if (m_showcollision) {
            drawCollisionDebug(m_ecs, m_collisiongrid, m_engine.debugDraw());
        }

        m_ecs.flushDestroyed();

        m_engine.render(m_ecs);
    }
    m_engine.waitIdle();
}

