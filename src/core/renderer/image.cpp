#include "image.h"
#include "device.h"
#include "errorcheck.h"
#include <cassert>

namespace Lumos
{
    bool createImage(Device& device, Image& image, const ImageDescription& imagedesc)
    {
        VkImageCreateInfo info {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .flags = imagedesc.flags,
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

        if (!VkCheck(vkCreateImage(device.m_handle, &info, nullptr, &image.m_handle))) {
            destroyImage(device, image);
            return false;
        }

        image.m_description = imagedesc;
        VkMemoryRequirements memrequirements;
        vkGetImageMemoryRequirements(device.m_handle, image.m_handle, &memrequirements);

        if (!allocateMemory(device, image.m_memory, memrequirements, imagedesc.properties)) {
            destroyImage(device, image);
            return false;
        }

        if (!VkCheck(vkBindImageMemory(device.m_handle, image.m_handle, image.m_memory.m_memory, 0))) {
            destroyImage(device, image);
            return false;
        }

        VkImageViewCreateInfo viewinfo {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = image.m_handle,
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

        if (!VkCheck(vkCreateImageView(device.m_handle, &viewinfo, nullptr, &image.m_view))) {
            destroyImage(device, image);
            return false;
        }

        return true;
    }

    void destroyImage(Device& device, Image& image)
    {
        if (image.m_view != VK_NULL_HANDLE) {
            vkDestroyImageView(device.m_handle, image.m_view, nullptr);
        }

        if (image.m_handle != VK_NULL_HANDLE) {
            vkDestroyImage(device.m_handle, image.m_handle, nullptr);
        }
        freeMemory(device, image.m_memory);
        image = {};
    }

    VkImageSubresourceRange fullrange(const Image& image)
    {
        return VkImageSubresourceRange {
            .aspectMask = image.m_description.aspect,
            .baseMipLevel = 0,
            .levelCount = image.m_description.miplevels,
            .baseArrayLayer = 0,
            .layerCount = image.m_description.arraylayers
        };
    }
} //namespace Lumos
