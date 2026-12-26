#include "engine.h"

#include <stdexcept>
#include <algorithm>
#include <filesystem>
#include "types.h"
#include "iapplication.h"
#include "overlay.h"
#include "resources/texture.h"
#include "math/projection.h"
#include "memory/heapcounter.h"
#include "scopedtimer.h"

namespace Lumos
{
    LumosEngine::LumosEngine() {}

    LumosEngine::~LumosEngine()
    {
        if (m_renderer) {
            destroyRenderer(*m_renderer);
        }
        if (m_window) {
            destroyWindow(*m_window);
        }
        m_framearena.destroy();
        m_arena.destroy();
    }

    bool LumosEngine::initEngine(i32 width, i32 height, std::string_view name, bool validation)
    {
        if (!m_initialized) {
            m_window = m_arena.make<Window>();
            if (!m_window || !createWindow(*m_window, width, height, name.data())) {
                m_initialized = false;
                return m_initialized;
            } else {
                setWindowTitle(*m_window, name.data());
                m_window->m_eventbus = &m_eventbus;
                m_input.attach(m_eventbus);
                m_initialized = true;
            }

            RendererConfig config = {
                .framesinflight = 2,
                .validationlayers = validation,
                .vsync = true
            };
            m_renderer = m_arena.make<Renderer>();
            if (!m_renderer || !createRenderer(*m_renderer, *m_window, config, m_arena, m_framearena)) {
                m_initialized = false;
                return m_initialized;
            }

            if (!createTextureStorage(m_textures, *m_renderer, m_arena)) {
                m_initialized = false;
                return m_initialized;
            }

            TextureHandle defaultcheckerboard;
            if (!loadTexture(m_textures, LUMOS_ASSET_DIR "/testjsons/defaultcheckerboard.ktx2", defaultcheckerboard)) {
                m_initialized = false;
                return m_initialized;
            }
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
        constexpr i32 maxsteps = 5;

        while (m_running)
        {
            m_framearena.reset();
            const auto framestart = ScopedTimer::clock::now();
            const u64 before = Allocators::g_heapallocs.load(std::memory_order_relaxed);
            m_sample = {};
            {
                ScopedTimer timer(m_sample[statSlot::Events]);
                processEvents();
            }
            if (m_overlay) {
                ScopedTimer timer(m_sample[statSlot::Overlay]);
                m_overlay->beginFrame();
                m_input.setBlocked(m_overlay->wantskeyboard(), m_overlay->wantsMouse());
            }

            const f64 delta = deltatime();
            {
                ScopedTimer timer(m_sample[statSlot::Update]);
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
                    app.fixedUpdate(static_cast<f32>(m_fixeddelta));
                    m_input.endFixedStep();
                    m_accumulator -= m_fixeddelta;
                    ++steps;
                }
                if (steps == maxsteps) {
                    m_accumulator = 0.0;
                }

                app.update(static_cast<f32>(delta), static_cast<f32>(m_accumulator / m_fixeddelta));
            }

            if (m_overlay) {
                ScopedTimer timer(m_sample[statSlot::Overlay]);
                m_overlay->draw(app);
            }
            render(app.world());

            auto& sample = m_sample;
            sample.heapallocsperframe = static_cast<u32>(Allocators::g_heapallocs.load(std::memory_order_relaxed) - before);
            sample.totalheapallocs = Allocators::g_heapalive.load(std::memory_order_relaxed);
            sample.totalheapbytes = Allocators::g_heapbytes.load(std::memory_order_relaxed);
            sample[statSlot::Frame] = std::chrono::duration<f32, std::milli>(ScopedTimer::clock::now() - framestart).count();
            sample[statSlot::Wait] = sample[statSlot::Fence] + sample[statSlot::Acquire] + sample[statSlot::Present];
            sample[statSlot::Work] = sample[statSlot::Frame] - sample[statSlot::Wait];
            m_framestats.push(sample);
        }
    }

    void LumosEngine::update(f64 dt)
    {
    }

    void LumosEngine::render(World::Ecs& ecs)
    {
        if (!m_renderer) {
            return;
        }
        RenderData renderdata;
        {
            ScopedTimer timer(m_sample[statSlot::BuildRenderData]);
            CameraData camera;
            {
                ScopedTimer timer(m_sample[statSlot::ForBuildCamera]);
                for (auto [ent, cam] : ecs.each<Camera>()) {
                    camera.target = cam.target;
                    camera.distance = cam.distance;
                    camera.pitch = cam.pitch;
                    camera.yaw = cam.yaw;
                    camera.fov = cam.fov;
                    camera.znear = cam.znear;
                    camera.zfar = cam.zfar;
                }
            }

            const u32 count = ecs.entityCountFromSmallestPool<CubeMesh, Transform>();
            std::span<MeshInstance> cubes = m_framearena.array<MeshInstance>(count);
            u32 i = 0;
            {
                ScopedTimer timer(m_sample[statSlot::ForBuildEntities]);
                for (auto [ent, cubemesh, transform] : ecs.each<CubeMesh, Transform>()) {
                    cubes[i] = {
                        .model = Math::modelMatrix2(transform.position, transform.rotation, transform.scale),
                        .color = cubemesh.color,
                        .emissive = cubemesh.emissive
                    };
                    ++i;
                }
            }

            renderdata = {
                .cameradata = camera,
                .cubes = cubes.first(i),
                .debuglines = m_debugdraw.vertices()
            };
        }
        const RenderStats rendstats = renderFrame(*m_renderer, renderdata);
        if (m_renderer->m_failed) {
            m_running = false;
        }
        m_debugdraw.clear();
        m_sample[statSlot::Fence] = rendstats.fencems;
        m_sample[statSlot::Acquire] = rendstats.acquirems;
        m_sample[statSlot::Present] = rendstats.presentms;
        m_sample[statSlot::Prepare] = rendstats.preparems;
        m_sample[statSlot::Record] = rendstats.recordms;
        m_sample[statSlot::Submit] = rendstats.submitms;
        m_sample[statSlot::GpuFrame] = rendstats.gpuframes;
        m_sample[statSlot::GpuScene] = rendstats.gpuscenes;
        m_sample[statSlot::GpuUi] = rendstats.gpuuims;
        m_sample.instances = rendstats.instances;
        m_sample.drawcalls = rendstats.drawcalls;
        m_gputimingvalid = rendstats.gpuvalid;
    }

    void LumosEngine::setTimeScale(f64 scale)
    {
        m_timescale = scale;
    }

    void LumosEngine::setFixedRate(f64 hz)
    {
        m_fixeddelta = 1.0 / hz;
    }

    void LumosEngine::setOverlay(Overlay* overlay)
    {
        m_overlay = overlay;
        m_renderer->m_overlay = overlay;
    }

    VulkanCtx LumosEngine::vulkanCtx() const
    {
        return vulkanContext(*m_renderer);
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

    Allocators::Arena& LumosEngine::frameArena()
    {
        return m_framearena;
    }

    const Allocators::Arena& LumosEngine::engineArena() const
    {
        return m_arena;
    }

    const Allocators::Arena& LumosEngine::swapchainArena() const
    {
        return m_renderer->m_swapchainarena;
    }

    std::pmr::memory_resource* LumosEngine::frameResource()
    {
        return &m_frameresource;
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
        return m_window;
    }

    bool LumosEngine::running() const
    {
        return m_running;
    }

    void LumosEngine::processEvents()
    {
        m_input.newFrame();
        pollWindowEvents();
        if (m_window->m_resized) {
            m_window->m_resized = false;
            m_renderer->m_framebufferresized = true;
        }
        if (shouldWindowClose(*m_window)) {
            m_running = false;
        }
    }

    const FrameStats& LumosEngine::frameStats() const
    {
        return m_framestats;
    }

    void LumosEngine::setVsync(bool enabled)
    {
        requestVsync(*m_renderer, enabled);
    }

    bool LumosEngine::vsync() const
    {
        return m_renderer->m_config.vsync;
    }

    bool LumosEngine::gputimingvalid() const
    {
        return m_gputimingvalid;
    }
    
    const DeviceMemoryStats& LumosEngine::memoryStats() const
    {
        return m_renderer->m_device.m_memstats;
    }

    void LumosEngine::setTitle(std::string_view title)
    {
        setWindowTitle(*m_window, title.data());
    }

    void LumosEngine::waitIdle()
    {
        vulkanWaitIdle(*m_renderer);
    }

    /********PRIVATE********/
    f64 LumosEngine::deltatime()
    {
        const auto cur = std::chrono::steady_clock::now();
        if (m_firstframe) {
            m_lastframe = cur;
            m_firstframe = false;
            return 0.0;
        }
        const std::chrono::duration<f64> delta  = cur - m_lastframe;
        m_lastframe = cur;
        constexpr f64 maxdelta = 0.1;
        return std::min(delta.count(), maxdelta);
    }
} //namespace Lumos
