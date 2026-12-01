#include "image.h"
#include "device.h"
#include <cassert>

namespace Lumos
{
    Image::Image(UniqueDeviceMemory memory, UniqueImage image, UniqueImageView view, ImageDescription description)
        : m_memory(std::move(memory))
        , m_image(std::move(image))
        , m_imageview(std::move(view))
        , m_description(description) {}

    std::expected<Image, VkResult> Image::create(Device& device, const ImageDescription& imagedesc)
    {
        VkImageCreateInfo imageinfo {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = imagedesc.format,
            .extent = {imagedesc.width, imagedesc.height, 1},
            .mipLevels = imagedesc.miplevels,
            .arrayLayers = imagedesc.arraylayers,
            .samples = imagedesc.samples,
            .tiling = imagedesc.tiling,
            .usage = imagedesc.usageflags,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
        };
        auto image = createUnique<vkDestroyImage>(device.device(), vkCreateImage, imageinfo);
        if (!image) {
            return std::unexpected(image.error());
        }

        VkMemoryRequirements memrequirements;
        vkGetImageMemoryRequirements(device.device(), image->handle(), &memrequirements);
        std::optional<uint32_t> memtype = device.findMemoryType(memrequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!memtype) {
            return std::unexpected(VK_ERROR_FEATURE_NOT_PRESENT);
        }
        VkMemoryAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = memrequirements.size,
            .memoryTypeIndex = memtype.value()
        };
        auto memory = createUnique<vkFreeMemory>(device.device(), vkAllocateMemory, allocinfo);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        if (const VkResult result = vkBindImageMemory(device.device(), image->handle(), memory->handle(), 0);
                result != VK_SUCCESS) {
            return std::unexpected(result);
        }

        VkImageViewCreateInfo imageviewinfo {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = image->handle(),
            .viewType = imagedesc.viewtype,
            .format = imagedesc.format,
            .components = {
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY,
            },
            .subresourceRange = {
                .aspectMask = imagedesc.aspect,
                .baseMipLevel = 0,
                .levelCount = imagedesc.miplevels,
                .baseArrayLayer = 0,
                .layerCount = imagedesc.arraylayers
            }
        };
        auto view = createUnique<vkDestroyImageView>(device.device(), vkCreateImageView, imageviewinfo);
        if (!view) {
            return std::unexpected(view.error());
        }
        return Image(std::move(*memory), std::move(*image), std::move(*view), imagedesc);
    }

    VkImage Image::image() const noexcept
    {
        return m_image.handle();
    }

    VkImageView Image::imageview() const noexcept
    {
        return m_imageview.handle();
    }

    const ImageDescription& Image::description() const noexcept
    {
        return m_description;
    }

    VkImageSubresourceRange Image::fullrange() const noexcept
    {
        return VkImageSubresourceRange {
            .aspectMask = m_description.aspect,
            .baseMipLevel = 0,
            .levelCount = m_description.miplevels,
            .baseArrayLayer = 0,
            .layerCount = m_description.arraylayers
        };
    }

    std::expected<UniqueImageView, VkResult> Image::createView(VkDevice device, uint32_t basemip, uint32_t mipcount,
                uint32_t baselayer, uint32_t layercount, VkImageViewType type) const
    {
        VkImageViewCreateInfo info {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = m_image.handle(),
            .viewType = m_description.viewtype,
            .format = m_description.format,
            .components = {
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY,
            },
            .subresourceRange = {
                .aspectMask = m_description.aspect,
                .baseMipLevel = 0,
                .levelCount = m_description.miplevels,
                .baseArrayLayer = 0,
                .layerCount = m_description.arraylayers
            }
        };
        auto view = createUnique<vkDestroyImageView>(device, vkCreateImageView, info);
        if (!view) {
            return std::unexpected(view.error());
        }
        return std::move(*view);
    }

} //namespace Lumos
