#pragma once
#include "memory/arena.h"
#include "memory/arenaresource.h"
#include "types.h"
#include "resources/resourcemanager.h"
#include "windowing/window.h"
#include "windowing/events.h"
#include "windowing/input.h"
#include "renderer/renderer.h"
#include "renderer/debugdraw.h"
#include "framestats.h"
#include "ecs/ecs.h"
#include <optional>
#include <string_view>
#include <chrono>

namespace Lumos
{
    class IApplication;
    class LumosEngine
    {
    public:
        LumosEngine();
        ~LumosEngine();
        [[nodiscard]] bool initEngine(i32 width, i32 height, std::string_view name, bool validation);
        void run(IApplication& app);
        void update(f64 dt);
        void render(World::Ecs& ecs);
        void setTimeScale(f64 scale);
        void setFixedRate(f64 hz);
        void setOverlay(Overlay* overlay);
        VulkanCtx vulkanCtx() const;
        void setPaused(bool paused);
        bool paused() const;
        void stepOnce();
        double timeScale() const;

        Allocators::Arena& frameArena();
        const Allocators::Arena& engineArena() const;
        const Allocators::Arena& swapchainArena() const;
        std::pmr::memory_resource* frameResource();
        ResourceManager* resourceManager();
        Window* window() const;
        const Input& input() const;
        DebugDraw& debugDraw();
        double deltatime();
        bool running() const;
        void processEvents();
        const FrameStats& frameStats() const;
        void setVsync(bool enabled);
        bool vsync() const;
        bool gputimingvalid() const;
        const DeviceMemoryStats& memoryStats() const;

        void setTitle(std::string_view title);
        void waitIdle();
    private:
        Allocators::Arena m_arena{Allocators::MiB(64)};
        Allocators::Arena m_framearena{Allocators::MiB(256)};
        Allocators::ArenaResource m_frameresource{m_framearena};
        bool m_initialized = false;
        bool m_running = true;
        std::chrono::steady_clock::time_point m_lastframe;
        bool m_firstframe = true;
        f64 m_fixeddelta = 1 / 60.0;
        f64 m_accumulator = 0.0;
        f64 m_timescale = 1.0;
        bool m_paused = false;
        bool m_steprequested = false;
        bool m_gputimingvalid = false;
        FrameStats m_framestats;
        FrameSample m_sample;
        std::vector<MeshInstance> m_cubes;

        Window* m_window = nullptr;
        Renderer* m_renderer = nullptr;
        std::optional<ResourceManager> m_resourcemanager;
        EventBus m_eventbus;
        Input m_input;
        DebugDraw m_debugdraw;
        Overlay* m_overlay = nullptr;

        void resize(i32 width, i32 height);
    };
} //namespace Lumos
