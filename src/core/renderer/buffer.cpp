#include "buffer.h"
#include "device.h"
#include "errorcheck.h"

namespace Lumos
{
    bool createBuffer(Device& device,
                      Buffer& buffer,
                      VkDeviceSize buffersize,
                      VkBufferUsageFlags usageflags,
                      VkMemoryPropertyFlags properties)
    {
        VkBufferCreateInfo bufferinfo {
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = buffersize,
            .usage = usageflags,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE
        };

        if(!VkCheck(vkCreateBuffer(device.m_handle, &bufferinfo, nullptr, &buffer.m_handle))) {
            return false;
        }
        buffer.m_size = buffersize;

        VkMemoryRequirements memrequirements;
        vkGetBufferMemoryRequirements(device.m_handle, buffer.m_handle, &memrequirements);

        if (!allocateMemory(device, buffer.m_memory, memrequirements, properties)) {
            destroyBuffer(device, buffer);
            return false;
        }

        if (!VkCheck(vkBindBufferMemory(device.m_handle, buffer.m_handle, buffer.m_memory.m_memory, 0))) {
            destroyBuffer(device, buffer);
            return false;
        }

        if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            if (!VkCheck(vkMapMemory(device.m_handle, buffer.m_memory.m_memory, 0, VK_WHOLE_SIZE, 0, &buffer.m_mappeddata))) {
                destroyBuffer(device, buffer);
                return false;
            }
        }
        return true;
    }

    void destroyBuffer(Device& device, Buffer& buffer)
    {
        if (buffer.m_handle != VK_NULL_HANDLE) {
            vkDestroyBuffer(device.m_handle, buffer.m_handle, nullptr);
        }
        freeMemory(device, buffer.m_memory);
        buffer = {};
    }
} //namespace Lumos
