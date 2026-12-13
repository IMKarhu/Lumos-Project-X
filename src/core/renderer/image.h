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
    class Image
    {
    public:
        static std::expected<Image, VkResult> create(Device& device, const ImageDescription& imagedesc);

        Image() = default;
        Image(Image&& other) noexcept = default;
        Image& operator=(Image&& other) noexcept = default;

        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;

        [[nodiscard]] VkImage image() const noexcept;
        [[nodiscard]] VkImageView imageview() const noexcept;
        const ImageDescription& description() const noexcept;
        VkImageSubresourceRange fullrange() const noexcept;

        std::expected<UniqueImageView, VkResult> createView(VkDevice device, uint32_t basemip, uint32_t mipcount,
                uint32_t baselayer, uint32_t layercount, VkImageViewType type) const;

    private:
        Image(DeviceMemory memory, UniqueImage image, UniqueImageView view, ImageDescription description);

        DeviceMemory m_memory;
        UniqueImage m_image;
        UniqueImageView m_imageview;
        ImageDescription m_description;
    };
} //namespace Lumos
