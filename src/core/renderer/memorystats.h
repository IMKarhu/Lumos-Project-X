#pragma once
#include "types.h"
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
            u32 heap = 0;
            u32 count = 0;
            u32 bytes = 0;
            u32 peakcount = 0;
            u32 peakbytes = 0;
        };
        std::array<Type, VK_MAX_MEMORY_TYPES> types{};
        u32 typecount = 0;
        u32 totalcount = 0;
        u32 peaktotalcount = 0;
        u32 totalbytes = 0;
        u32 maxallocations = 0;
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
