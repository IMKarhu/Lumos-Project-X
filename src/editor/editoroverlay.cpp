#include "editoroverlay.h"
#include "engine/engine.h"
#include "memory/heapcounter.h"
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
        ImVec4* colors = style.Colors;
        colors[ImGuiCol_Text]                   = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
        colors[ImGuiCol_TextDisabled]           = ImVec4(0.58f, 0.58f, 0.58f, 1.00f);
        colors[ImGuiCol_WindowBg]               = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
        colors[ImGuiCol_ChildBg]                = ImVec4(0.17f, 0.17f, 0.17f, 0.00f);
        colors[ImGuiCol_PopupBg]                = ImVec4(0.14f, 0.14f, 0.14f, 0.94f);
        colors[ImGuiCol_Border]                 = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
        colors[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_FrameBg]                = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        colors[ImGuiCol_FrameBgHovered]         = ImVec4(0.19f, 0.25f, 0.31f, 1.00f);
        colors[ImGuiCol_FrameBgActive]          = ImVec4(0.21f, 0.33f, 0.47f, 1.00f);
        colors[ImGuiCol_TitleBg]                = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_TitleBgActive]          = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.00f, 0.00f, 0.00f, 0.51f);
        colors[ImGuiCol_MenuBarBg]              = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
        colors[ImGuiCol_ScrollbarBg]            = ImVec4(0.02f, 0.02f, 0.02f, 0.53f);
        colors[ImGuiCol_ScrollbarGrab]          = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.41f, 0.41f, 0.41f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.51f, 0.51f, 0.51f, 1.00f);
        colors[ImGuiCol_CheckMark]              = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_CheckboxSelectedBg]     = ImVec4(0.16f, 0.20f, 0.24f, 1.00f);
        colors[ImGuiCol_SliderGrab]             = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_SliderGrabActive]       = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_Button]                 = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_ButtonHovered]          = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_ButtonActive]           = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
        colors[ImGuiCol_Header]                 = ImVec4(0.39f, 0.03f, 0.32f, 0.76f);
        colors[ImGuiCol_HeaderHovered]          = ImVec4(0.39f, 0.03f, 0.32f, 1.00f);
        colors[ImGuiCol_HeaderActive]           = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_Separator]              = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
        colors[ImGuiCol_SeparatorHovered]       = ImVec4(0.10f, 0.40f, 0.75f, 0.78f);
        colors[ImGuiCol_SeparatorActive]        = ImVec4(0.10f, 0.40f, 0.75f, 1.00f);
        colors[ImGuiCol_ResizeGrip]             = ImVec4(0.26f, 0.59f, 0.98f, 0.20f);
        colors[ImGuiCol_ResizeGripHovered]      = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
        colors[ImGuiCol_ResizeGripActive]       = ImVec4(0.26f, 0.59f, 0.98f, 0.95f);
        colors[ImGuiCol_InputTextCursor]        = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
        colors[ImGuiCol_TabHovered]             = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
        colors[ImGuiCol_Tab]                    = ImVec4(0.39f, 0.03f, 0.32f, 0.69f);
        colors[ImGuiCol_TabSelected]            = ImVec4(0.81f, 0.00f, 0.64f, 1.00f);
        colors[ImGuiCol_TabSelectedOverline]    = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_TabDimmed]              = ImVec4(0.07f, 0.10f, 0.15f, 0.97f);
        colors[ImGuiCol_TabDimmedSelected]      = ImVec4(0.14f, 0.26f, 0.42f, 1.00f);
        colors[ImGuiCol_TabDimmedSelectedOverline]  = ImVec4(0.50f, 0.50f, 0.50f, 0.00f);
        colors[ImGuiCol_DockingPreview]         = ImVec4(0.26f, 0.59f, 0.98f, 0.70f);
        colors[ImGuiCol_DockingEmptyBg]         = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        colors[ImGuiCol_PlotLines]              = ImVec4(1.00f, 0.00f, 0.80f, 1.00f);
        colors[ImGuiCol_PlotLinesHovered]       = ImVec4(1.00f, 0.43f, 0.35f, 1.00f);
        colors[ImGuiCol_PlotHistogram]          = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
        colors[ImGuiCol_PlotHistogramHovered]   = ImVec4(1.00f, 0.60f, 0.00f, 1.00f);
        colors[ImGuiCol_TableHeaderBg]          = ImVec4(0.28f, 0.28f, 0.29f, 1.00f);
        colors[ImGuiCol_TableBorderStrong]      = ImVec4(0.40f, 0.40f, 0.45f, 1.00f);
        colors[ImGuiCol_TableBorderLight]       = ImVec4(0.32f, 0.32f, 0.34f, 1.00f);
        colors[ImGuiCol_TableRowBg]             = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_TableRowBgAlt]          = ImVec4(1.00f, 1.00f, 1.00f, 0.06f);
        colors[ImGuiCol_TextLink]               = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_TextSelectedBg]         = ImVec4(0.26f, 0.59f, 0.98f, 0.35f);
        colors[ImGuiCol_TreeLines]              = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
        colors[ImGuiCol_DragDropTarget]         = ImVec4(1.00f, 1.00f, 0.00f, 0.90f);
        colors[ImGuiCol_DragDropTargetBg]       = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        colors[ImGuiCol_UnsavedMarker]          = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
        colors[ImGuiCol_NavCursor]              = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
        colors[ImGuiCol_NavWindowingHighlight]  = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
        colors[ImGuiCol_NavWindowingDimBg]      = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
        colors[ImGuiCol_ModalWindowDimBg]       = ImVec4(0.80f, 0.80f, 0.80f, 0.35f);

        ImGui_ImplGlfw_InitForVulkan(engine.window()->m_window, true);
        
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
            if (m_showbenchmark) {
                benchmark(app);
            }
            if (m_showarenas) {
                arenaStats(app.world());
            }
            ImGui::ShowDemoWindow();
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
        ImGui::Begin("Stats and graphs");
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
        const auto frame = stats.summary(statSlot::Frame);
        const auto work = stats.summary(statSlot::Work);
        ImGui::Text("%.0f FPS | frame %.2f ms | work %.2f ms",
                frame.avg > 0.0f ? 1000.0f /frame.avg : 0.0f, frame.avg, work.avg);
        ImGui::Text("Instances %u | draw calls %u", stats.last().instances, stats.last().drawcalls);
        ImGui::PlotLines("##work", stats.history(statSlot::Work), stats.count(), stats.oldest(),
                "CPU work ms", 0.0f, 20.0f, ImVec2(-1.0f, 60.0f));
        if (m_engine.gputimingvalid()) {
            const auto gpu = stats.summary(statSlot::GpuFrame);
            const auto scene = stats.summary(statSlot::GpuScene);
            ImGui::Text("GPU %.2f ms (scene %.2f, UI %.2f) | p99 %.2f",
                    gpu.avg, scene.avg, stats.summary(statSlot::GpuUi).avg, gpu.p99);
            ImGui::PlotLines("##gpu", stats.history(statSlot::GpuFrame), stats.count(), stats.oldest(),
                    "GPU frame ms", 0.0f, 20.0f, ImVec2(-1.0f, 60.0f));
        } else {
            ImGui::TextUnformatted("GPU n/a");
        }
        if (ImGui::CollapsingHeader("FrameStats")) {
            if (ImGui::BeginTable("slots", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("slot");
                ImGui::TableSetupColumn("avg ms");
                ImGui::TableSetupColumn("p99 ms");
                ImGui::TableSetupColumn("max ms");
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < CPUSLOTCOUNT; ++i) {
                    const auto summary = stats.summary(static_cast<statSlot>(i));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(slotName(static_cast<statSlot>(i)));
                    if(ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s",slotDesc(static_cast<statSlot>(i)));
                    }
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.avg);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.p99);
                    ImGui::TableNextColumn(); ImGui::Text("%.3f", summary.max);
                }
                ImGui::EndTable();
            }
        }
        const DeviceMemoryStats& mem = m_engine.memoryStats();
        ImGui::Text("Heap allocs per frame: %u", stats.last().heapallocsperframe);
        ImGui::SameLine();
        if (ImGui::Button("Break on next alloc")) {
            Allocators::g_breakonalloc = true;
        }
        ImGui::Text("Live heap allocs: %llu", stats.last().totalheapallocs);
        ImGui::Text("Live heap bytes allocated: %.2f MB", static_cast<f64>(stats.last().totalheapbytes) / (1024 * 1024));
        ImGui::Text("Device Memory: %u allocations (peak %u, limit %u) | %.1f MB",
                mem.totalcount, mem.peaktotalcount, mem.maxallocations,
                static_cast<f64>(mem.totalbytes) / (1024.0 * 1024.0));
        if (ImGui::CollapsingHeader("Memory types")) {
            if (ImGui::BeginTable("memtypes", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("type");
                ImGui::TableSetupColumn("heap");
                ImGui::TableSetupColumn("flags");
                ImGui::TableSetupColumn("count");
                ImGui::TableSetupColumn("MB");
                ImGui::TableSetupColumn("peak");
                ImGui::TableHeadersRow();
                for (uint32_t i = 0; i < mem.typecount; ++i) {
                    const auto& t = mem.types[i];
                    if (t.peakcount == 0) {
                        continue;
                    }
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", i);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", t.heap);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(memoryFlagsString(t.flags).c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", t.count);
                    ImGui::TableNextColumn();
                    ImGui::Text("%.2f", static_cast<double>(t.bytes) / (1024.0 * 1024.0));
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", t.peakcount);
                }
                ImGui::EndTable();
            }
        }
        ImGui::End();
    }

    void EditorOverlay::arenaStats(const World::Ecs& ecs)
    {
        auto bytes = [](size_t bytes) {
            const f64 kib = static_cast<f64>(bytes) / 1024;
            if (kib < 1024.0) {
                ImGui::Text("%.1f KiB", kib);
            } else {
                ImGui::Text("%.1f MiB", kib);
            }
        };

        struct Row
        {
            const char* name;
            const Allocators::Arena& arena;
        };

        const std::array rows {
            Row { "Engine", m_engine.engineArena() },
            Row { "Frame", m_engine.frameArena() },
            Row { "Swapchain", m_engine.swapchainArena() },
            Row { "Ecs", ecs.arena() }
        };

        ImGui::Begin("Arenas", &m_showarenas);
        if (ImGui::BeginTable("arenas", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("arena");
            ImGui::TableSetupColumn("full", ImGuiTableColumnFlags_WidthFixed, 200.0f);
            ImGui::TableSetupColumn("used");
            ImGui::TableSetupColumn("committed");
            ImGui::TableSetupColumn("reserved");
            ImGui::TableHeadersRow();
            for (const Row& row : rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.name);
                ImGui::TableNextColumn();
                ImGui::ProgressBar(static_cast<f32>(row.arena.used()) / static_cast<f32>(row.arena.reserved()), ImVec2(-1.0f, ImGui::GetTextLineHeight()));
                ImGui::TableNextColumn();
                bytes(row.arena.used());
                ImGui::TableNextColumn();
                bytes(row.arena.committed());
                ImGui::TableNextColumn();
                bytes(row.arena.reserved());
            }
            ImGui::EndTable();
        }
        ImGui::End();
    }
    
    void EditorOverlay::drawMenuBar()
    {
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("Tools")) {
            ImGui::MenuItem("Stats and Graphs", nullptr, &m_showtoolbar);
            ImGui::MenuItem("Benchmark", nullptr, &m_showbenchmark);
            ImGui::MenuItem("Arena graphs", nullptr, &m_showarenas);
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

    void EditorOverlay::benchmark(IApplication& app)
    {
        ImGui::Begin("Benchmark");
        if (ImGui::Button("Fill to almost max instances")) {
            spawnStressEntities(app.world(), 9000);
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear stress entities")) {
            clearStressEntities(app.world());
        }

        if (m_benchmark.state() == Benchmark::State::Idle | m_benchmark.state() == Benchmark::State::Done) {
            if (ImGui::Button("Run baseline")) {
                m_engine.setVsync(false);
                m_benchmark.start();
            }
        } else {
            ImGui::Text("%s %u", m_benchmark.state() == Benchmark::State::Warmup ? "Warmup" : "Capturing", m_benchmark.progress());
        }
        m_benchmark.push(m_engine.frameStats().last(), m_engine.gputimingvalid());

        if (m_benchmark.state() == Benchmark::State::Done) {
            const std::string row = m_benchmark.resulRow(m_engine.memoryStats().totalcount);
            ImGui::TextUnformatted(row.c_str());
            if (ImGui::Button("Copy results")) {
                ImGui::SetClipboardText(row.c_str());
            }
        }
        ImGui::End();
    }

    void EditorOverlay::spawnStressEntities(World::Ecs& ecs, uint32_t target)
    {
        const uint32_t current = m_engine.frameStats().last().instances;
        if (current >= target) {
            return;
        }
        const uint32_t count = target - current;
        const uint32_t side = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<float>(count))));
        constexpr float spacing = 0.4f;
        const float half = 0.5f * spacing * static_cast<float>(side - 1);

        for (uint32_t i = 0; i < count; ++i) {
            const float x = static_cast<float>(i % side) * spacing - half;
            const float z = static_cast<float>(i / side) * spacing - half;
            auto ent = ecs.createEntity("stress cube");
            Transform t;
            t.position = {x, 3.0f, z};
            t.scale = {0.3f, 0.3f, 0.3f};
            ecs.addComponent(ent, t);
            ecs.addComponent(ent, CubeMesh{{0.3f, 0.6f, 0.9f, 1.0f}});
            m_stressentities.push_back(ent);
        }
    }

    void EditorOverlay::clearStressEntities(World::Ecs& ecs)
    {
        for (auto ent : m_stressentities) {
            ecs.queueDestroy(ent);
        }
        ecs.flushDestroyed();
        m_stressentities.clear();
    }
}
