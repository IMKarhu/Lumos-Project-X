#pragma once
#include "engine/engine.h"
#include "engine/iapplication.h"
#include "engine/overlay.h"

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

            void drawToolbar();
            void drawHierarchy(Ecs& ecs);
            void drawMenuBar();
    };
}
