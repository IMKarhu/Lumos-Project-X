#pragma once
#include <vulkan/vulkan.h>
#include "memory/arena.h"
#include <span>

namespace Lumos
{
    struct Device;
    struct Window;

    struct SwapChain
    {
        VkSwapchainKHR m_handle = VK_NULL_HANDLE;
        VkFormat m_colorformat = VK_FORMAT_UNDEFINED;
        VkFormat m_uiformat = VK_FORMAT_UNDEFINED;
        VkExtent2D m_extent;
        std::span<VkImage> m_images;
        std::span<VkImageView> m_views;
        std::span<VkImageView> m_uiviews;
        std::span<VkSemaphore> m_renderfinishedsemaphores;
    };

    [[nodiscard]] bool createSwapChain(Device& device, SwapChain& swapchain, Window& window, bool vsync, Allocators::Arena& arena, Allocators::Arena& scratch);
    void destroySwapChain(Device& device, SwapChain& swapchain);
} //namespace Lumos
