#pragma once
#include <vulkan/vulkan.h>

namespace Lumos
{
    class Device;
    
    class DeviceMemory
    {
    public:
        DeviceMemory() = default;
        ~DeviceMemory();

        DeviceMemory(const DeviceMemory& other) = delete;
        DeviceMemory& operator=(const DeviceMemory& other) = delete;

        DeviceMemory(DeviceMemory&& other) noexcept;
        DeviceMemory& operator=(DeviceMemory&& other) noexcept;

        [[nodiscard]] VkDeviceMemory handle() const noexcept;
        [[nodiscard]] VkDeviceSize size() const noexcept;
        [[nodiscard]] uint32_t memoryType() const noexcept;
        void reset();
    private:
        DeviceMemory(Device* device, VkDeviceMemory memory, VkDeviceSize size, uint32_t type);
        friend class Device;
        Device* m_device = nullptr;
        VkDeviceMemory m_memory = VK_NULL_HANDLE;
        VkDeviceSize m_size = 0;
        uint32_t m_type = 0;
    };
} // namespace Lumos
