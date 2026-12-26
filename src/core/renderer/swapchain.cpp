#include "swapchain.h"
#include "device.h"
#include "../windowing/window.h"
#include "engine/logging.h"
#include "errorcheck.h"
#include "memory/arenascope.h"

#include <print>
#include <algorithm>
#include <utility>

namespace Lumos
{
    static VkSurfaceFormatKHR swapchainSurfaceFormat(std::span<const VkSurfaceFormatKHR> formats)
    {
        ConsoleLogger logger;
        for (auto& format : formats) {
            if (format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                LS_LOG_INFO(logger,"SwapChain surface format: VK_FORMAT_B8G8R8A8_SRGB and colorSpace: VK_COLOR_SPACE_SRGB_NONLINEAR_KHR");
                return format;
            }
        }
        return formats[0];
    }

    static VkPresentModeKHR swapchainPresentMode(std::span<const VkPresentModeKHR> presentmodes, bool vsync)
    {
        ConsoleLogger logger;
        if (vsync) {
            LS_LOG_INFO(logger, "using VK_PRESENT_MODE_FIFO_KHR");
            return VK_PRESENT_MODE_FIFO_KHR;
        }

        if (std::ranges::find(presentmodes, VK_PRESENT_MODE_MAILBOX_KHR) != presentmodes.end()) {
            LS_LOG_INFO(logger, "using VK_PRESENT_MODE_MAILBOX_KHR");
            return VK_PRESENT_MODE_MAILBOX_KHR;
        }
        
        if (std::ranges::find(presentmodes, VK_PRESENT_MODE_IMMEDIATE_KHR) != presentmodes.end()) {
            LS_LOG_INFO(logger, "using VK_PRESENT_MODE_IMMEDIATE_KHR");
            return VK_PRESENT_MODE_IMMEDIATE_KHR;
        }
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    static VkExtent2D swapExtent(const VkSurfaceCapabilitiesKHR& capabilities, const Window& window)
    {
        if (capabilities.currentExtent.width != std::numeric_limits<u32>::max()) {
            return capabilities.currentExtent;
        }

        glm::ivec2 size = framebufferSize(window);
        VkExtent2D actualExtent = {
            static_cast<uint32_t>(size.x),
            static_cast<uint32_t>(size.y)
        };

        actualExtent.width = std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        actualExtent.height = std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actualExtent;
    }

    static bool createView(Device& device, VkImage image, VkFormat format, VkImageView& view)
    {
        VkImageViewCreateInfo info {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = image,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = format,
            .components = {
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY,
            },
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1
            }
        };

        return VkCheck(vkCreateImageView(device.m_handle, &info, nullptr, &view));
    }


    static bool createImageObjects(Device& device, SwapChain& swapchain)
    {
        const VkSemaphoreCreateInfo semaphoreinfo {
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
        };

        for (u32 i = 0; i < swapchain.m_images.size(); ++i) {
            if (!createView(device, swapchain.m_images[i], swapchain.m_colorformat, swapchain.m_views[i])) {
                return false;
            }

            if (!createView(device, swapchain.m_images[i], swapchain.m_uiformat, swapchain.m_uiviews[i])) {
                return false;
            }

            if (!VkCheck(vkCreateSemaphore(device.m_handle, &semaphoreinfo, nullptr, &swapchain.m_renderfinishedsemaphores[i]))) {
                return false;
            }
        }
        return true;
    }

    bool createSwapChain(Device& device, SwapChain& swapchain, Window& window, bool vsync, Allocators::Arena& arena, Allocators::Arena& scratch)
    {
        Allocators::ArenaScope scope(scratch);

        VkSurfaceCapabilitiesKHR capabilities;
        if (!VkCheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.m_phandle, device.m_surface, &capabilities))) {
            return false;
        }

        u32 formatcount = 0;
        if (!VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(device.m_phandle, device.m_surface, &formatcount, nullptr))) {
            return false;
        }
        std::span<VkSurfaceFormatKHR> formats = scratch.array<VkSurfaceFormatKHR>(formatcount);
        if (!VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(device.m_phandle, device.m_surface, &formatcount, formats.data()))) {
            return false;
        }

        u32 modecount = 0;
        if (!VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(device.m_phandle, device.m_surface, &modecount, nullptr))) {
            return false;
        }
        std::span<VkPresentModeKHR> modes = scratch.array<VkPresentModeKHR>(modecount);
        if (!VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(device.m_phandle, device.m_surface, &modecount, modes.data()))) {
            return false;
        }

        // const SwapChainSupportDetails swapchainsupport = m_device.querySwapChainSupport(m_device.pdevice());
        const VkSurfaceFormatKHR surfaceformat = swapchainSurfaceFormat(formats);
        const VkPresentModeKHR presentmode = swapchainPresentMode(modes, vsync);
        const VkExtent2D extent = swapExtent(capabilities, window);

        u32 mincount = capabilities.minImageCount + 1;
        if (capabilities.maxImageCount > 0) {
            mincount = std::min(mincount, capabilities.maxImageCount);
        }

        VkSwapchainCreateInfoKHR swapinfo {
            .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
            .surface = device.m_surface,
            .minImageCount = mincount,
            .imageFormat = surfaceformat.format,
            .imageColorSpace = surfaceformat.colorSpace,
            .imageExtent = extent,
            .imageArrayLayers = 1,
            .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .preTransform = capabilities.currentTransform,
            .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            .presentMode = presentmode,
            .clipped = VK_TRUE
        };

        // ui needs UNORM view of the same images
        const VkFormat viewformats[] = { VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM };
        VkImageFormatListCreateInfo formatlist {
            .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO,
            .viewFormatCount = 2,
            .pViewFormats = viewformats
        };
        const bool srgb = surfaceformat.format == VK_FORMAT_B8G8R8A8_SRGB;
        if (srgb) {
            swapinfo.pNext = &formatlist;
            swapinfo.flags = VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR;
        }

        const u32 families[] = { device.m_graphicsfamily, device.m_presentfamily };
        if (device.m_graphicsfamily != device.m_presentfamily) {
            swapinfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            swapinfo.queueFamilyIndexCount = 2;
            swapinfo.pQueueFamilyIndices = families;
        }

        if (!VkCheck(vkCreateSwapchainKHR(device.m_handle, &swapinfo, nullptr, &swapchain.m_handle))) {
            return false;
        }
        swapchain.m_colorformat = surfaceformat.format;
        swapchain.m_uiformat = srgb ? VK_FORMAT_B8G8R8A8_UNORM : surfaceformat.format;
        swapchain.m_extent = extent;

        u32 imagecount = 0;
        vkGetSwapchainImagesKHR(device.m_handle, swapchain.m_handle, &imagecount, nullptr);
        swapchain.m_images = arena.array<VkImage>(imagecount);
        swapchain.m_views = arena.array<VkImageView>(imagecount);
        swapchain.m_uiviews = arena.array<VkImageView>(imagecount);
        swapchain.m_renderfinishedsemaphores = arena.array<VkSemaphore>(imagecount);

        if (swapchain.m_renderfinishedsemaphores.empty()) {
            destroySwapChain(device, swapchain);
            return false;
        }

        if (!VkCheck(vkGetSwapchainImagesKHR(device.m_handle, swapchain.m_handle, &imagecount, swapchain.m_images.data()))) {
            destroySwapChain(device, swapchain);
            return false;
        }

        if (!createImageObjects(device, swapchain)) {
            destroySwapChain(device, swapchain);
            return false;
        }

        ConsoleLogger logger;
        LS_LOG_INFO(logger, std::format("Swapchain: {} images, {}, {}", swapchain.m_images.size(),
                    string_VkFormat(swapchain.m_colorformat), string_VkPresentModeKHR(presentmode)));
        return true;
    }

    void destroySwapChain(Device& device, SwapChain& swapchain)
    {
        for (VkImageView view : swapchain.m_views) {
            vkDestroyImageView(device.m_handle, view, nullptr);
        }

        for (VkImageView view : swapchain.m_uiviews) {
            vkDestroyImageView(device.m_handle, view, nullptr);
        }

        for (VkSemaphore semaphore : swapchain.m_renderfinishedsemaphores) {
            vkDestroySemaphore(device.m_handle, semaphore, nullptr);
        }

        vkDestroySwapchainKHR(device.m_handle, swapchain.m_handle, nullptr);
        swapchain = {};
    }
} //namespace Lumos
