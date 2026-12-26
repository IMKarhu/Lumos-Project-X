#pragma once
#include <vulkan/vulkan.h>
#include "memory/arena.h"

#include <optional>
#include <vector>
#include <expected>
#include <glm/glm.hpp>

#include "rendererconfig.h"
#include "devicememory.h"
#include "memorystats.h"
namespace Lumos
{
    struct SwapChainSupportDetails
    {
        VkSurfaceCapabilitiesKHR capabilities;
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;
    };

    struct Window;
    class Buffer;

    struct Device
    {
        VkInstance m_instance = VK_NULL_HANDLE;
        VkSurfaceKHR m_surface = VK_NULL_HANDLE;
        VkDevice m_handle = VK_NULL_HANDLE;
        VkPhysicalDevice m_phandle = VK_NULL_HANDLE;
        VkQueue m_graphicsqueue = VK_NULL_HANDLE;
        VkQueue m_presentqueue = VK_NULL_HANDLE;
        VkDebugUtilsMessengerEXT m_debugmessenger = VK_NULL_HANDLE;
        u32 m_graphicsfamily = 0;
        u32 m_presentfamily = 0;
        u32 m_timestampvalidbits = 0;
        VkPhysicalDeviceProperties m_properties{};
        DeviceMemoryStats m_memstats;
    };

    [[nodiscard]] bool createDevice(Device& device, Window& window, const RendererConfig& config, Allocators::Arena& scratch);
    void destroyDevice(Device& device);
    bool allocateMemory(Device& device, DeviceMemory& memory, const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties);
    void freeMemory(Device& device, DeviceMemory& memory);
    VkFormat findDepthFormat(const Device& device);

} //namespace Lumos
