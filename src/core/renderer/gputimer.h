#pragma once
#include <vulkan/vulkan.h>
#include "types.h"
#include <array>

namespace Lumos
{
    struct Device;

    enum class Scope : u8
    {
        Frame,
        Scene,
        Ui,
        Count
    };

    inline constexpr u32 GPUSCOPECOUNT = static_cast<u32>(Scope::Count);
    static constexpr u32 QUERIESPERFRAME = GPUSCOPECOUNT * 2;
    using GpuTimes = std::array<f32, GPUSCOPECOUNT>;

    struct GpuTimer
    {
        VkQueryPool m_querypool = VK_NULL_HANDLE;
        u64 m_mask = 0;
        f64 m_nspertick = 0.0;
    };

    bool createGpuTimer(Device& device, GpuTimer& timer, u32 framesinflight);
    void destroyGpuTimer(Device& device, GpuTimer& timer);
    bool gpuTimerEnabled(const GpuTimer& timer);
    void resetGpuTimer(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx);
    void beginGpuScope(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx, Scope scope);
    void endGpuScope(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx, Scope scope);
    bool collectGpuTimes(Device& device, GpuTimer& timer, u32 frameidx, GpuTimes& times);
} // namespace Lumos
