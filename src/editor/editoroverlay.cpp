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
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsClassic();
        ImGuiStyle& style = ImGui::GetStyle();
        // style.Alpha = 1.0f;
        // style.FramePadding = ImVec2(4, 2);
        // for (int i = 0; i < ImGuiCol_COUNT; i++) {
        //     /*float linear = (srgb <= 0.04045f) ? srgb / 12.92f : pow((srgb + 0.055f)
        //      * / 1.055f, 2.4f);*/
        //
        //     ImVec4 &col = style.Colors[i];
        //     col.x = col.x <= 0.04045f ? col.x / 12.92f
        //                               : pow((col.x + 0.055f) / 1.055f, 2.4f);
        //     col.y = col.y <= 0.04045f ? col.y / 12.92f
        //                               : pow((col.y + 0.055f) / 1.055f, 2.4f);
        //     col.z = col.z <= 0.04045f ? col.z / 12.92f
        //                     : pow((col.z + 0.055f) / 1.055f, 2.4f);
        // }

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
            drawMenuBar();
            // drawToolbar();
            ImGui::ShowDemoWindow();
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
        return m_visible && ImGui::GetIO().WantCaptureMouse;
    }

    bool EditorOverlay::wantskeyboard()
    {
        return m_visible && ImGui::GetIO().WantCaptureKeyboard;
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
            m_engine.stepOnce();
        }
        ImGui::EndDisabled();
        float scale = static_cast<float>(m_engine.timeScale());
        if (ImGui::SliderFloat("Time Scale", &scale, 0.0f, 2.0f)) {
            m_engine.setTimeScale(scale);
        }
        ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
        ImGui::End();
    }
    
    void EditorOverlay::drawMenuBar()
    {
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("Tools")) {
            ImGui::MenuItem("Toolbar", nullptr, &m_showtoolbar);
            ImGui::EndMenu();
        }
        const char* label = m_engine.paused() ? "Play" : "Pause";
        const ImGuiStyle& style = ImGui::GetStyle();
        const float width = ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f;
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - width) * 0.5f);
        if (ImGui::Button(label)) {
            m_engine.setPaused(!m_engine.paused());
        }
        ImGui::EndMainMenuBar();
    }
}
