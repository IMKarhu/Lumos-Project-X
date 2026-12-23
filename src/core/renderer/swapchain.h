#pragma once
#include <vulkan/vulkan.h>
#include "vkunique.h"
#include "rendererconfig.h"

#include <vector>

namespace Lumos
{
    class Device;
    struct Window;

    class SwapChain
    {
    public:
        explicit SwapChain(Device& device, Window& window, const RendererConfig& config = {}, VkSwapchainKHR oldswapchain = VK_NULL_HANDLE);
        ~SwapChain();

        SwapChain(const SwapChain&) = delete;
        SwapChain operator=(const SwapChain&) = delete;

        VkSwapchainKHR swapchain() const;
        VkFormat imageformat() const;
        VkFormat uiformat() const;
        VkExtent2D extent() const;
        const std::vector<VkImage>& images() const;
        const std::vector<VkImageView>& imageviews() const;
        const std::vector<VkImageView>& uiviews() const;
        const std::vector<UniqueSemaphore>& renderfinishedsemaphores() const;
        bool initialized() const;

    private:
        Device& m_device;
        Window& m_window;
        bool m_initialized = false;
        RendererConfig m_config;
        VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
        std::vector<VkImage> m_swapchainimages;
        VkFormat m_swapchainimageformat;
        VkFormat m_uiformat;
        VkExtent2D m_swapchainextent;
        std::vector<VkImageView> m_swapchainimageviews;
        std::vector<VkImageView> m_uiimageviews;

        std::vector<UniqueSemaphore> m_renderfinishedsemaphores;

        void createSwapchain(VkSwapchainKHR oldswapchain);
        void createImageViews();
        [[nodiscard]] VkResult createRenderSemaphores();
        VkSurfaceFormatKHR swapchainSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats);
        VkPresentModeKHR swapchainPresentMode(const std::vector<VkPresentModeKHR>& presentmodes);
        VkExtent2D swapExtent(const VkSurfaceCapabilitiesKHR& capabilities, Window& window);
    };
} //namespace Lumos
