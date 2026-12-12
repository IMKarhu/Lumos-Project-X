#pragma once
#include <cstdint>
#include <algorithm>
#include <numeric>
#include <string_view>
#include <array>

namespace Lumos
{
    enum class statSlot : uint8_t
    {
        Frame,
        Wait,
        Fence, Acquire, Present,
        Work,
        Events, Overlay, Update, BuildRenderData, Prepare, Record, Submit,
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
        uint32_t instances = 0;
        uint32_t drawcalls = 0;

        float& operator[](statSlot slot) { return ms[static_cast<size_t>(slot)]; }
        float operator[](statSlot slot) const { return ms[static_cast<size_t>(slot)]; }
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

        void push(const FrameSample& sample)
        {
            for (size_t i = 0; i < CPUSLOTCOUNT; ++i) {
                m_history[i][m_head] = sample.ms[i];
            }
            m_lastsample = sample;
            m_head = (m_head + 1) % HISTORY;
            m_count = std::min(m_count + 1, HISTORY);
        }

        Summary summary(statSlot slot) const
        {
            //return empty for the first frame
            //otherwise there would be division by 0
            if (m_count == 0) {
                return {};
            }

            //copy samples into temporary array
            //calculate average and max
            std::array<float, HISTORY> tmp;
            const auto& history = m_history[static_cast<size_t>(slot)];
            std::copy_n(history.begin(), m_count, tmp.begin());
            const auto end = tmp.begin() + m_count;

            const float sum = std::accumulate(tmp.begin(), end, 0.0f);
            const size_t p99idx = std::min<size_t>(static_cast<size_t>(m_count * 0.99f),
                    m_count - 1);
            const auto p99it = tmp.begin() + p99idx;
            std::nth_element(tmp.begin(), p99it, end);
            const float max = *std::max_element(p99it, end);

            return { sum / static_cast<float>(m_count), *p99it, max};
        }

        const float* history(statSlot slot) const
        {
            return m_history[static_cast<size_t>(slot)].data();
        }

        int count() const
        {
            return static_cast<int>(m_count);
        }

        int oldest() const
        {
            return m_count < HISTORY ? 0 : static_cast<int>(m_head);
        }

        const FrameSample& last() const
        {
            return m_lastsample;
        }

    private:
        std::array<std::array<float, HISTORY>, CPUSLOTCOUNT> m_history{};
        FrameSample m_lastsample{};
        uint32_t m_head = 0;
        uint32_t m_count = 0;
    };
} // namespace Lumos
