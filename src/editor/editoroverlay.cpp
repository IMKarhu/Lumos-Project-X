#include "editoroverlay.h"
#include "engine/game.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>

namespace Lumos::Editor
{
    EditorOverlay::EditorOverlay(LumosEngine& engine)
        : m_engine(engine)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        ImGui::StyleColorsDark();

        ImGui_ImplGlfw_InitForVulkan(engine.window()->handle(), true);
        
        const auto ctx = engine.vulkanCtx();
        m_colorformat = ctx.colorformat;

        ImGui_ImplVulkan_InitInfo info{};
        info.ApiVersion = VK_API_VERSION_1_4;
        info.Instance = ctx.instance;
        info.PhysicalDevice = ctx.pdevice;
        info.Device = ctx.device;
        info.QueueFamily = ctx.queuefamily;
        info.Queue = ctx.queue;
        info.DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE;
        info.MinImageCount = 2;
        info.ImageCount = ctx.imagecount;
        info.UseDynamicRendering = true;

        auto& rendering = info.PipelineInfoMain.PipelineRenderingCreateInfo;
        rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &m_colorformat;
        rendering.depthAttachmentFormat = ctx.depthformat;

        ImGui_ImplVulkan_Init(&info);
    }

    EditorOverlay::~EditorOverlay()
    {
        m_engine.waitIdle();
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    void EditorOverlay::beginFrame()
    {
        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
    }

    void EditorOverlay::draw(Game& game)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
            m_visible = !m_visible;
        }
        if (m_visible) {
            drawToolbar();
            // drawHierarchy(game.world());
            // ImGui::Begin("Inspector");
            // if (m_hasselection && game.world().contains(m_selected)) {
            //     m_inspector.draw(game.world(), m_selected);
            // }
            // ImGui::End();
        }
        ImGui::Render();
    }

    void EditorOverlay::record(VkCommandBuffer cmdbuf)
    {
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmdbuf);
    }

    bool EditorOverlay::wantsMouse()
    {
        return false;
    }

    bool EditorOverlay::wantskeyboard()
    {
        return false;
    }

    void EditorOverlay::drawToolbar()
    {
        ImGui::Begin("Toolbar");
        bool paused = m_engine.paused();
        if (ImGui::Checkbox("Paused", &paused)) {
            m_engine.setPaused(paused);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!paused);
        if (ImGui::Button("Step")) {
            m_engine.setpOnce();
        }
        ImGui::EndDisabled();
        float scale = static_cast<float>(m_engine.timeScale());
        if (ImGui::SliderFloat("Time Scale", &scale, 0.0f, 2.0f)) {
            m_engine.setTimeScale(scale);
        }
        ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
        ImGui::End();
    }
}
