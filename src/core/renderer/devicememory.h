#pragma once
#include "types.h"
#include <vulkan/vulkan.h>

namespace Lumos
{
    struct DeviceMemory
    {
        VkDeviceMemory m_memory = VK_NULL_HANDLE;
        VkDeviceSize m_size = 0;
        u32 m_type = 0;
    };
} // namespace Lumos
