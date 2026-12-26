#pragma once
#include "types.h"
#include <cstdint>
#include <algorithm>
#include <numeric>
#include <array>
#include <span>

namespace Lumos
{
    enum class statSlot : uint8_t
    {
        Frame,
        Wait,
        Fence, Acquire, Present,
        Work,
        Events, Overlay, Update, BuildRenderData, ForBuildCamera , ForBuildEntities, Prepare, Record, Submit,
        GpuFrame, GpuScene, GpuUi,
        Count
    };
    inline constexpr size_t CPUSLOTCOUNT = static_cast<size_t>(statSlot::Count);

    constexpr const char* slotName(statSlot slot) {
        switch(slot)
        {
            case statSlot::Frame:
                return "Frame";
            case statSlot::Wait:
                return "Wait";
            case statSlot::Fence:
                return "  Fence";
            case statSlot::Acquire:
                return "  Acquire";
            case statSlot::Present:
                return "  Present";
            case statSlot::Work:
                return "work";
            case statSlot::Events:
                return "  Events";
            case statSlot::Overlay:
                return "  Overlay";
            case statSlot::Update:
                return "  Update";
            case statSlot::BuildRenderData:
                return "  Build RenderData";
            case statSlot::ForBuildCamera:
                return "    ForBuildCamera";
            case statSlot::ForBuildEntities:
                return "    ForBuildEntities";
            case statSlot::Prepare:
                return "  Prepare";
            case statSlot::Record:
                return "  Record";
            case statSlot::Submit:
                return "  Submit";
            case statSlot::GpuFrame:
                return "GPU Frame";
            case statSlot::GpuScene:
                return "GPU Scene";
            case statSlot::GpuUi:
                return "GPU Ui";
            case statSlot::Count: break;
        }
        return "?";
    }

    constexpr const char* slotDesc(statSlot slot) {
        switch(slot)
        {
            case statSlot::Frame:
                return "How long whole frame took clock::now() - framestart";
            case statSlot::Wait:
                return "How long in the frame was just waiting: fence + acquire + present";
            case statSlot::Fence:
                return "How long we wait for fence at the start of frame";
            case statSlot::Acquire:
                return "How long we acquireNextImage takes";
            case statSlot::Present:
                return "How long presenting takes. Also swapchain recreation is included";
            case statSlot::Work:
                return "How long in the frame CPU was actually doing stuff";
            case statSlot::Events:
                return "Engine events: Lumos::processEvents()";
            case statSlot::Overlay:
                return "Editor Overlay draw()";
            case statSlot::Update:
                return "Application FixedUpdate and every frame Update";
            case statSlot::BuildRenderData:
                return "How long LumosEngine::render() takes to build renderdata that is passed to renderer";
            case statSlot::ForBuildCamera:
                return "How long it takes to build camera data";
            case statSlot::ForBuildEntities:
                return "how long it takes to build meshinstance data for all entities";
            case statSlot::Prepare:
                return "How long Renderer::prepareFrame() takes";
            case statSlot::Record:
                return "How long Renderer::recordCommands() take";
            case statSlot::Submit:
                return "How long ending cmdbuf, resetting fence, and submitting takes";
            case statSlot::GpuFrame:
                return "How long whole frame takes on for GPU to compute";
            case statSlot::GpuScene:
                return "How long Scene drawing Take for the GPU";
            case statSlot::GpuUi:
                return "How long Ui takes to draw for the GPU";
            case statSlot::Count: break;
        }
        return "?";
    }

    struct FrameSample
    {
        std::array<float, CPUSLOTCOUNT> ms{};
        u32 instances = 0;
        u32 drawcalls = 0;
        u32 heapallocsperframe = 0;
        u64 totalheapallocs = 0;
        u64 totalheapbytes = 0;

        f32& operator[](statSlot slot) { return ms[static_cast<size_t>(slot)]; }
        f32 operator[](statSlot slot) const { return ms[static_cast<size_t>(slot)]; }
    };

    //CPU Only
    class FrameStats
    {
    public:
        static constexpr uint32_t HISTORY = 512;
        struct Summary
        {
            float avg = 0.0f;
            float p99 = 0.0f;
            float max = 0.0f;
        };

        void push(const FrameSample& sample);
        Summary summary(statSlot slot) const;
        const float* history(statSlot slot) const;
        int count() const;
        int oldest() const;
        const FrameSample& last() const;
    private:
        std::array<std::array<float, HISTORY>, CPUSLOTCOUNT> m_history{};
        FrameSample m_lastsample{};
        uint32_t m_head = 0;
        uint32_t m_count = 0;

    };

    inline FrameStats::Summary summarize(std::span<float> values) {
        if (values.empty()) {
            return {};
        }
        const float sum = std::accumulate(values.begin(), values.end(), 0.0f);
        const size_t p99idx = std::min<size_t>(static_cast<size_t>(values.size() * 0.99f),
                values.size() - 1);
        const auto p99it = values.begin() + p99idx;
        std::nth_element(values.begin(), p99it, values.end());
        const float max = *std::max_element(p99it, values.end());

        return { sum / static_cast<float>(values.size()), *p99it, max };
    }

} // namespace Lumos
