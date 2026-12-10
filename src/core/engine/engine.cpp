#include "engine.h"

#include <print>
#include <stdexcept>
#include <algorithm>
#include <filesystem>
#include "iapplication.h"
#include "overlay.h"
#include "resources/texture.h"
#include "math/projection.h"

namespace Lumos
{
    LumosEngine::LumosEngine() {}

    bool LumosEngine::initEngine(int width, int height, const std::string& name)
    {
        if (!m_initialized) {
            m_window = std::make_unique<Window>();
            // very much redundant check since if anything crucial fails in init. we throw runtime error
            // and otherwise we always return true
            if (!m_window->initWindow(width, height, name)) {
                m_initialized = false;
                return m_initialized;
            } else {
                m_window->setWindowTitle(name);
                m_window->setResizeCallback([this](int width, int height) {
                        resize(width, height);
                });
                m_window->setEventBus(&m_eventbus);
                m_input.attach(m_eventbus);
                m_initialized = true;
            }

            RendererConfig config {
                .framesinflight = 2,
                .validationlayers = true,
                .vsync = true
            };
            m_renderer = std::make_unique<Renderer>(*m_window, config);
            if (!m_renderer->initialized()) {
                m_initialized = false;
                return m_initialized;
            }

            m_resourcemanager = std::make_unique<ResourceManager>(*m_renderer);
            auto checkboard = m_resourcemanager->load<Lumos::Texture>("default_checkerboard",
                    std::filesystem::path(LUMOS_ASSET_DIR)/"testjsons"/"defaultcheckerboard.ktx2");

            m_initialized = true;
        }
        return m_initialized;
    }

    void LumosEngine::run(IApplication& app)
    {
        // this should never happen
        // now that initializing is checked even before application is constructed
        if (!m_initialized) {
            throw std::runtime_error("Engine not initialized");
        }
        m_running = true;
        constexpr int maxsteps = 5;

        while (m_running)
        {
            processEvents();
            if (m_overlay) {
                m_overlay->beginFrame();
                m_input.setBlocked(m_overlay->wantskeyboard(), m_overlay->wantsMouse());
            }

            const double delta = deltatime();
            if (!m_paused) {
                m_accumulator += delta * m_timescale;
            } else if (m_steprequested) {
                m_accumulator = m_fixeddelta;
                m_steprequested = false;
            }

            int steps = 0;
            while (m_accumulator >= m_fixeddelta && steps < maxsteps)
            {
                m_input.beginFixedStep();
                app.fixedUpdate(static_cast<float>(m_fixeddelta));
                m_input.endFixedStep();
                m_accumulator -= m_fixeddelta;
                ++steps;
            }
            if (steps == maxsteps) {
                m_accumulator = 0.0;
            }

            app.update(static_cast<float>(delta), static_cast<float>(m_accumulator / m_fixeddelta));
            if (m_overlay) {
                m_overlay->draw(app);
            }
            render(app.world());
        }
        waitIdle();
    }

    void LumosEngine::update(double dt)
    {
    }

    void LumosEngine::render(Ecs& ecs)
    {
        if (!m_renderer) {
            return;
        }
        RenderData renderdata{};
        for (auto ent : ecs.view<Camera>()) {
            auto& cam = ecs.getComponent<Camera>(ent);
            renderdata.cameradata.target = cam.target;
            renderdata.cameradata.distance = cam.distance;
            renderdata.cameradata.pitch = cam.pitch;
            renderdata.cameradata.yaw = cam.yaw;
            renderdata.cameradata.fov = cam.fov;
            renderdata.cameradata.znear = cam.znear;
            renderdata.cameradata.zfar = cam.zfar;
        }
        for (auto ent : ecs.view<CubeMesh, Transform>()) {
            const auto& cube = ecs.getComponent<CubeMesh>(ent);
            const auto& transform = ecs.getComponent<Transform>(ent);
            renderdata.cubes.push_back({
                .model = Math::modelMatrix(transform.position, transform.rotation, transform.scale),
                .color = cube.color,
                .emissive = cube.emissive
            });
        }
        renderdata.debuglines = m_debugdraw.takeVertices();
        m_renderer->render(renderdata);
    }

    void LumosEngine::setTimeScale(double scale)
    {
        m_timescale = scale;
    }

    void LumosEngine::setFixedRate(double hz)
    {
        m_fixeddelta = 1.0 / hz;
    }

    void LumosEngine::setOverlay(Overlay* overlay)
    {
        m_overlay = overlay;
        m_renderer->setOverlay(overlay);
    }

    VulkanCtx LumosEngine::vulkanCtx() const
    {
        return m_renderer->context();
    }

    void LumosEngine::setPaused(bool paused)
    {
        m_paused = paused;
    }

    bool LumosEngine::paused() const
    {
        return m_paused;
    }

    void LumosEngine::stepOnce()
    {
        m_steprequested = true;
    }

    double LumosEngine::timeScale() const
    {
        return m_timescale;
    }

    ResourceManager* LumosEngine::resourceManager() const
    {
        return m_resourcemanager.get();
    }

    const Input& LumosEngine::input() const
    {
        return m_input;
    }

    DebugDraw& LumosEngine::debugDraw()
    {
        return m_debugdraw;
    }

    Window* LumosEngine::window() const
    {
        return m_window.get();
    }

    bool LumosEngine::running() const
    {
        return m_running;
    }

    void LumosEngine::processEvents()
    {
        m_input.newFrame();
        m_window->pollEvents();
        if (m_window->shouldClose()) {
            m_running = false;
        }
    }

    void LumosEngine::setTitle(const std::string& title)
    {
        m_window->setWindowTitle(title);
    }

    void LumosEngine::waitIdle()
    {
        m_renderer->waitIdle();
    }

    /********PRIVATE********/
    double LumosEngine::deltatime()
    {
        const auto cur = std::chrono::steady_clock::now();
        if (m_firstframe) {
            m_lastframe = cur;
            m_firstframe = false;
            return 0.0;
        }
        const std::chrono::duration<double> delta  = cur - m_lastframe;
        m_lastframe = cur;
        constexpr double maxdelta = 0.1;
        return std::min(delta.count(), maxdelta);
    }

    void LumosEngine::resize(int width, int height)
    {
        m_renderer->windowResized(true);
    }
} //namespace Lumos
