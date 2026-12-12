#include "gputimer.h"
#include "device.h"

namespace Lumos
{
    void GpuTimer::create(const Device& device, uint32_t framesinflight)
    {
        uint32_t bits = device.timestampvalidbits();
        if (bits == 0) {
            return;
        }
        
        m_mask = bits >= 64 ? ~0ull : (1ull << bits) - 1;
        m_nspertick = static_cast<double>(device.properties().limits.timestampPeriod);

        const VkQueryPoolCreateInfo info {
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP,
            .queryCount = framesinflight * QUERIESPERFRAME
        };
        auto pool = createUnique<vkDestroyQueryPool>(device.device(), vkCreateQueryPool, info);
        if (!pool) {
            return;
        }
        m_querypool = std::move(*pool);
        m_written.assign(framesinflight, 0);
    }

    bool GpuTimer::enabled() const
    {
        return static_cast<bool>(m_querypool);
    }

    void GpuTimer::reset(VkCommandBuffer cmdbuf, uint32_t frameidx)
    {
        if (!enabled()) {
            return;
        }
        vkCmdResetQueryPool(cmdbuf, m_querypool.handle(), frameidx * QUERIESPERFRAME, QUERIESPERFRAME);
        m_written[frameidx] = 1;
    }

    void GpuTimer::begin(VkCommandBuffer cmdbuf, uint32_t frameidx, Scope scope)
    {
        if (!enabled()) {
            return;
        }
        vkCmdWriteTimestamp2(cmdbuf,
                VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,
                m_querypool.handle(),
                query(frameidx, scope, false));
    }

    void GpuTimer::end(VkCommandBuffer cmdbuf, uint32_t frameidx, Scope scope)
    {
        if (!enabled()) {
            return;
        }
        vkCmdWriteTimestamp2(cmdbuf,
                VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                m_querypool.handle(),
                query(frameidx, scope, true));
    }

    bool GpuTimer::collect(VkDevice device, uint32_t frameidx, Results& results)
    {
        if (!enabled() || !m_written[frameidx]) {
            return false;
        }
        m_written[frameidx] = 0;

        std::array<uint64_t, QUERIESPERFRAME> ticks{};
        const VkResult result = vkGetQueryPoolResults(device,
                m_querypool.handle(),
                frameidx * QUERIESPERFRAME,
                QUERIESPERFRAME,
                sizeof(ticks),
                ticks.data(),
                sizeof(uint64_t),
                VK_QUERY_RESULT_64_BIT);

        if (result != VK_SUCCESS) {
            return false;
        }

        for (uint32_t i = 0; i < GPUSCOPECOUNT; ++i) {
            const uint64_t delta = (ticks[i * 2 + 1] - ticks[i * 2]) & m_mask;
            results[i] = static_cast<float>(static_cast<double>(delta) * m_nspertick / 1.0e6);
        }
        return true;
    }
    
    uint32_t GpuTimer::query(uint32_t frameidx, Scope scope, bool isend)
    {
        return frameidx * QUERIESPERFRAME + static_cast<uint32_t>(scope) * 2 + (isend ? 1 : 0);
    }

} // namespace Lumos
