#pragma once
#include <vector>
#include "engine/engine.h"
#include "types.h"
#include "engine/iapplication.h"
#include "engine/overlay.h"
#include "editorbenchmark.h"

namespace Lumos::Editor
{
    class EditorOverlay : public Lumos::Overlay
    {
        public:
            explicit EditorOverlay(LumosEngine& engine);
            ~EditorOverlay() override;
            void beginFrame() override;
            void draw(IApplication& app) override;
            void record(VkCommandBuffer cmdbuf) override;
            bool wantsMouse() override;
            bool wantskeyboard() override;
        private:
            LumosEngine& m_engine;
            VkFormat m_colorformat;
            bool m_visible = false;
            Entity m_selected = 0;
            bool m_hasselection = false;
            bool m_showtoolbar = false;
            bool m_showbenchmark = false;
            bool m_showarenas = false;
            std::vector<Entity> m_stressentities;
            Benchmark m_benchmark;

            void timingStats();
            void arenaStats(const World::Ecs& ecs);
            void drawHierarchy(World::Ecs& ecs);
            void drawMenuBar();
            void benchmark(IApplication& app);
            void spawnStressEntities(World::Ecs& ecs, uint32_t target);
            void clearStressEntities(World::Ecs& ecs);
    };
}
