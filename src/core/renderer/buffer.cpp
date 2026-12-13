#include "buffer.h"
#include <utility>

#include "device.h"

namespace Lumos
{
    Buffer::Buffer(DeviceMemory memory, UniqueBuffer buffer, VkDeviceSize buffersize, void* mappeddata)
        : m_buffermemory{std::move(memory)}
        , m_buffer{std::move(buffer)}
        , m_size(buffersize)
        , m_mappeddata(mappeddata) {}

    VkBuffer Buffer::buffer() const noexcept
    {
        return m_buffer.handle();
    }

    VkDeviceSize Buffer::bufferSize() const noexcept
    {
        return m_size;
    }

    void* Buffer::mappeddata() const noexcept
    {
        return m_mappeddata;
    }

    std::expected<Buffer, VkResult> Buffer::create(Device& device,
            VkDeviceSize buffersize, VkBufferUsageFlags usageflags, VkMemoryPropertyFlags properties)
    {
        VkBufferCreateInfo bufferinfo {
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = buffersize,
            .usage = usageflags,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE
        };
        auto buf = createUnique<vkDestroyBuffer>(device.device(), vkCreateBuffer, bufferinfo);
        if (!buf) {
            return std::unexpected(buf.error());
        }

        VkMemoryRequirements memrequirements;
        vkGetBufferMemoryRequirements(device.device(), buf.value().handle(), &memrequirements);

        std::optional<uint32_t> memtype = device.findMemoryType(memrequirements.memoryTypeBits, properties);
        if (!memtype) {
            return std::unexpected(VK_ERROR_FEATURE_NOT_PRESENT);
        }
        auto buffermemory = device.allocateMemory(memrequirements.size, *memtype);
        if (!buffermemory) {
            return std::unexpected(buffermemory.error());
        }

        VkResult resultbind = vkBindBufferMemory(device.device(), buf->handle(), buffermemory->handle(), 0);
        if (resultbind != VK_SUCCESS) {
            return std::unexpected(resultbind);
        }
        void* mappeddata = nullptr;
        if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            if (const VkResult result = vkMapMemory(device.device(), buffermemory->handle(), 0, VK_WHOLE_SIZE, 0, &mappeddata);
                    result != VK_SUCCESS) {
                return std::unexpected(result);
            }
        }

        return Buffer(std::move(*buffermemory), std::move(*buf), buffersize, mappeddata);
    }

} //namespace Lumos
