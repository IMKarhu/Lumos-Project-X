#pragma once
#include <cstdint>
#include <array>
#include <string>
#include <vulkan/vulkan.h>

namespace Lumos
{
    struct DeviceMemoryStats
    {
        struct Type
        {
            VkMemoryPropertyFlags flags = 0;
            uint32_t heap = 0;
            uint32_t count = 0;
            uint32_t bytes = 0;
            uint32_t peakcount = 0;
            uint32_t peakbytes = 0;
        };
        std::array<Type, VK_MAX_MEMORY_TYPES> types{};
        uint32_t typecount = 0;
        uint32_t totalcount = 0;
        uint32_t peaktotalcount = 0;
        uint32_t totalbytes = 0;
        uint32_t maxallocations = 0;
    };

    inline std::string memoryFlagsString(VkMemoryPropertyFlags flags)
    {
        std::string s;
        if (flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
            s += "DeviceLocal ";
        }
        if (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            s += "HostVisible ";
        }
        if (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) {
            s += "Coherent ";
        }
        if (flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) {
            s += "Cached ";
        }
        if (flags & VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT) {
            s += "Lazy ";
        }
        return s.empty() ? "-" : s;
    }
} // namespace Lumos
