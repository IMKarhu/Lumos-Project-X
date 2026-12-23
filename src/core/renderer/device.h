#pragma once
#include <vulkan/vulkan.h>

#include <optional>
#include <vector>
#include <expected>
#include <glm/glm.hpp>

#include "rendererconfig.h"
#include "devicememory.h"
#include "memorystats.h"
namespace Lumos
{

    struct QueueFamilyIndices
    {
        std::optional<uint32_t> graphicsFamily;
        std::optional<uint32_t> presentFamily;

        bool isComplete()
        {
            return graphicsFamily.has_value() && presentFamily.has_value();
        }
    };

    struct SwapChainSupportDetails
    {
        VkSurfaceCapabilitiesKHR capabilities;
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;
    };

    struct Window;
    class Buffer;
    class Device
    {
    public:
        explicit Device(Window& window, const RendererConfig config = {});
        ~Device();

        Device(const Device&) = delete;
        Device operator=(const Device&) = delete;

        VkDevice device() const;
        VkPhysicalDevice pdevice() const;
        VkInstance instance() const;
        VkSurfaceKHR surface() const;
        VkQueue graphicsQueue() const;
        VkQueue presentQueue() const;
        VkPhysicalDeviceProperties properties() const;
        uint32_t timestampvalidbits() const;
        bool initialized() const;

        QueueFamilyIndices findQueueFamilies(VkPhysicalDevice pdevice);
        SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice pdevice);
        std::optional<uint32_t> findMemoryType(uint32_t typefilter, VkMemoryPropertyFlags flags);

        VkFormat findSupportedFormat(const std::vector<VkFormat>& formats,
                                     VkImageTiling tiling,
                                     VkFormatFeatureFlags flags);
        VkFormat depthformat();
        bool stenchilComponent(VkFormat format);
        const DeviceMemoryStats& memoryStats() const;
        std::expected<DeviceMemory, VkResult> allocateMemory(VkDeviceSize size, uint32_t memorytype);
    private:
        friend class DeviceMemory;
        Window& m_window;
        bool createInstance();
        bool createSurface();
        void pickPhysicalDevice();
        void createLogicalDevice();
        bool deviceSuitable(VkPhysicalDevice pdevice);

        RendererConfig m_config;
        DeviceMemoryStats m_memstats;
        bool m_initialized = false;
        VkInstance m_instance = VK_NULL_HANDLE;
        VkSurfaceKHR m_surface = VK_NULL_HANDLE;
        VkDevice m_device = VK_NULL_HANDLE;
        VkPhysicalDevice m_physicaldevice = VK_NULL_HANDLE;
        VkQueue m_graphicsqueue = VK_NULL_HANDLE;
        VkQueue m_presentqueue = VK_NULL_HANDLE;
        VkDebugUtilsMessengerEXT m_debugmessenger = VK_NULL_HANDLE;
        VkPhysicalDeviceProperties m_properties{};
        uint32_t m_timestampvalidbits = 0;
        void freeMemory(VkDeviceMemory memory, VkDeviceSize size, uint32_t memorytype);
        void initMemoryStats();
        bool checkDeviceExtensionSupport(VkPhysicalDevice pdevice);
        bool checkValidationSupport() const;
        void createDebugMessenger();
    };
} //namespace Lumos
