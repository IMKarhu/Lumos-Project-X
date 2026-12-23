#pragma once
#include <expected>
#include <vulkan/vulkan.h>

#include "vkunique.h"
#include "devicememory.h"

namespace Lumos
{
    struct ImageDescription
    {
        uint32_t width = 1;
        uint32_t height = 1;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageUsageFlags usageflags = 0;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        uint32_t miplevels = 1;
        uint32_t arraylayers = 1;
        VkImageViewType viewtype = VK_IMAGE_VIEW_TYPE_2D;
        VkImageCreateFlags flags = 0;
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
        VkImageTiling tiling = VK_IMAGE_TILING_OPTIMAL;
        VkMemoryPropertyFlags properties = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    };
    class Device;

    struct Image
    {
        VkImage m_handle = VK_NULL_HANDLE;
        VkImageView m_view = VK_NULL_HANDLE;
        DeviceMemory m_memory;
        ImageDescription m_description;
    };
    
    [[nodiscard]] bool createImage(Device& device, Image& image, const ImageDescription& imagedesc);
    void destroyImage(Device& device, Image& image);
    VkImageSubresourceRange fullrange(const Image& image);
} //namespace Lumos
