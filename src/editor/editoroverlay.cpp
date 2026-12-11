#include "editoroverlay.h"
#include "engine/engine.h"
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

        ImGui_ImplGlfw_InitForVulkan(engine.window()->handle(), true);
        
        const auto ctx = engine.vulkanCtx();
        m_colorformat = ctx.uiformat;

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
        rendering.depthAttachmentFormat = VK_FORMAT_UNDEFINED;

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

    void EditorOverlay::draw(IApplication& app)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
            m_visible = !m_visible;
        }
        if (m_visible) {
            drawMenuBar();
            if (m_showtoolbar) {
                timingStats();
            }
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

    void EditorOverlay::timingStats()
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
        bool vsync = m_engine.vsync();
        if (ImGui::Checkbox("VSync", &vsync)) {
            m_engine.setVsync(vsync);
        }

        const FrameStats& stats = m_engine.frameStats();
        const auto frame = stats.summary(CpuSlot::Frame);
        const auto work = stats.summary(CpuSlot::Work);
        ImGui::Text("%.0f FPS | frame %.2f ms | work %.2f ms",
                frame.avg > 0.0f ? 1000.0f /frame.avg : 0.0f, frame.avg, work.avg);
        ImGui::Text("Instances %u | draw calls %u", stats.last().instances, stats.last().drawcalls);
        ImGui::PlotLines("##work", stats.history(CpuSlot::Work), stats.count(), stats.oldest(),
                "CPU work ms", 0.0f, 20.0f, ImVec2(-1.0f, 60.0f));
        if (ImGui::CollapsingHeader("CPU Slots")) {
            if (ImGui::BeginTable("cpuslots", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("slot");
                ImGui::TableSetupColumn("avg");
                ImGui::TableSetupColumn("p99");
                ImGui::TableSetupColumn("max");
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < CPUSLOTCOUNT; ++i) {
                    const auto summary = stats.summary(static_cast<CpuSlot>(i));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(CPUSLOTNAMES[i].data());
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.avg);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.p99);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.max);
                }
                ImGui::EndTable();
            }
        }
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
