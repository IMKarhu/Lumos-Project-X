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
            if (m_showbenchmark) {
                benchmark(app);
            }
            // ImGui::ShowDemoWindow();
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
        ImGui::Text("heap allocs: %u", stats.last().heapallocs);
        ImGui::SameLine();
        if (ImGui::Button("break on next alloc")) {
            Allocators::g_breakonalloc = true;
        }
        ImGui::Text("Device Memory: %u allocations (peak %u, limit %u) | %.1f MB",
                mem.totalcount, mem.peaktotalcount, mem.maxallocations,
                static_cast<double>(mem.totalbytes) / (1024.0 * 1024.0));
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
    
    void EditorOverlay::drawMenuBar()
    {
        if (!ImGui::BeginMainMenuBar()) {
            return;
        }
        if (ImGui::BeginMenu("Tools")) {
            ImGui::MenuItem("Stats and Graphs", nullptr, &m_showtoolbar);
            ImGui::MenuItem("Benchmark", nullptr, &m_showbenchmark);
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

    void EditorOverlay::spawnStressEntities(Ecs& ecs, uint32_t target)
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

    void EditorOverlay::clearStressEntities(Ecs& ecs)
    {
        for (auto ent : m_stressentities) {
            ecs.queueDestroy(ent);
        }
        ecs.flushDestroyed();
        m_stressentities.clear();
    }
}
