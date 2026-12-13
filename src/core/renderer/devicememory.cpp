#include "devicememory.h"
#include <utility>

#include "device.h"

namespace Lumos
{
    DeviceMemory::~DeviceMemory()
    {
        reset();
    }

    DeviceMemory::DeviceMemory(DeviceMemory&& other) noexcept
        : m_device(other.m_device)
        , m_memory(std::exchange(other.m_memory, VK_NULL_HANDLE))
        , m_size(other.m_size)
        , m_type(other.m_type) {}

    DeviceMemory& DeviceMemory::operator=(DeviceMemory&& other) noexcept
    {
        if (this != &other) {
            reset();
            m_device = other.m_device;
            m_memory = std::exchange(other.m_memory, VK_NULL_HANDLE);
            m_size = other.m_size;
            m_type = other.m_type;
        }
        return *this;
    }

    VkDeviceMemory DeviceMemory::handle() const noexcept
    {
        return m_memory;
    }

    VkDeviceSize DeviceMemory::size() const noexcept
    {
        return m_size;
    }

    uint32_t DeviceMemory::memoryType() const noexcept
    {
        return m_type;
    }

    void DeviceMemory::reset()
    {
        if (m_memory != VK_NULL_HANDLE) {
            m_device->freeMemory(m_memory, m_size, m_type);
            m_memory = VK_NULL_HANDLE;
        }
    }

    DeviceMemory::DeviceMemory(Device* device, VkDeviceMemory memory, VkDeviceSize size, uint32_t type)
        : m_device(device)
        , m_memory(memory)
        , m_size(size)
        , m_type(type) {}

} // namespace Lumos
