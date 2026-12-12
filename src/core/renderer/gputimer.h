#pragma once
#include <array>
#include <vector>
#include <cstdint>
#include <vulkan/vulkan.h>
#include "vkunique.h"

namespace Lumos
{
    class Device;

    enum class Scope : uint8_t
    {
        Frame,
        Scene,
        Ui,
        Count
    };

    inline constexpr uint32_t GPUSCOPECOUNT = static_cast<uint32_t>(Scope::Count);

    class GpuTimer
    {
    public:
        using Results = std::array<float, GPUSCOPECOUNT>;

        void create(const Device& device, uint32_t framesinflight);
        bool enabled() const;
        void reset(VkCommandBuffer cmdbuf, uint32_t frameidx);
        void begin(VkCommandBuffer cmdbuf, uint32_t frameidx, Scope scope);
        void end(VkCommandBuffer cmdbuf, uint32_t frameidx, Scope scope);
        bool collect(VkDevice device, uint32_t frameidx, Results& results);
    private:
        static constexpr uint32_t QUERIESPERFRAME = GPUSCOPECOUNT * 2;
        UniqueQueryPool m_querypool;
        std::vector<uint8_t> m_written;
        uint64_t m_mask = 0;
        double m_nspertick = 0.0;

        uint32_t query(uint32_t frameidx, Scope scope, bool isend);
    };
} // namespace Lumos
