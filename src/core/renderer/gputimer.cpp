#include "gputimer.h"
#include "device.h"
#include "errorcheck.h"

namespace Lumos
{
    static u32 queryIndex(u32 frameidx, Scope scope, bool issend)
    {
        return frameidx * QUERIESPERFRAME + static_cast<u32>(scope) * 2 + (issend ? 1 : 0);
    }

    bool createGpuTimer(Device& device, GpuTimer& timer, u32 framesinflight)
    {
        uint32_t bits = device.m_timestampvalidbits;
        if (bits == 0) {
            return false;
        }
        
        timer.m_mask = bits >= 64 ? ~0ull : (1ull << bits) - 1;
        timer.m_nspertick = static_cast<f64>(device.m_properties.limits.timestampPeriod);

        const VkQueryPoolCreateInfo info {
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP,
            .queryCount = framesinflight * QUERIESPERFRAME
        };
        if (!VkCheck(vkCreateQueryPool(device.m_handle, &info, nullptr, &timer.m_querypool))) {
            return false;
        }

        // reset once after creation to avoid validation errors
        // reading should just return VK_NOT_READY
        vkResetQueryPool(device.m_handle, timer.m_querypool, 0, info.queryCount);
        return true;
    }

    void destroyGpuTimer(Device& device, GpuTimer& timer)
    {
        vkDestroyQueryPool(device.m_handle, timer.m_querypool, nullptr);
        timer = {};
    }

    bool gpuTimerEnabled(const GpuTimer& timer)
    {
        return timer.m_querypool != VK_NULL_HANDLE;
    }

    void resetGpuTimer(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx)
    {
        if (!gpuTimerEnabled(timer)) {
            return;
        }
        vkCmdResetQueryPool(cmdbuf, timer.m_querypool, frameidx * QUERIESPERFRAME, QUERIESPERFRAME);
    }

    void beginGpuScope(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx, Scope scope)
    {
        if (!gpuTimerEnabled(timer)) {
            return;
        }

        vkCmdWriteTimestamp2(cmdbuf, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, timer.m_querypool, queryIndex(frameidx, scope, false));
    }

    void endGpuScope(GpuTimer& timer, VkCommandBuffer cmdbuf, u32 frameidx, Scope scope)
    {
        if (!gpuTimerEnabled(timer)) {
            return;
        }

        vkCmdWriteTimestamp2(cmdbuf, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, timer.m_querypool, queryIndex(frameidx, scope, true));
    }

    bool collectGpuTimes(Device& device, GpuTimer& timer, u32 frameidx, GpuTimes& times)
    {
        if (!gpuTimerEnabled(timer)) {
            return false;
        }

        std::array<u64, QUERIESPERFRAME> ticks{};
        const VkResult result = vkGetQueryPoolResults(device.m_handle, timer.m_querypool, frameidx * QUERIESPERFRAME, QUERIESPERFRAME, sizeof(ticks), ticks.data(), sizeof(u64), VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS) {
            return false;
        }

        for (u32 i = 0; i < GPUSCOPECOUNT; ++i) {
            const u64 delta = (ticks[i * 2 + 1] - ticks[i * 2]) & timer.m_mask;
            times[i] = static_cast<float>(static_cast<double>(delta) * timer.m_nspertick / 1.0e6);
        }
        return true;
    }
} // namespace Lumos
