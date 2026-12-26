#pragma once
#include <ranges>
#include <cassert>
#include <cstring>
#include <cstddef>
#include <span>
#include <vulkan/vulkan.h>

#include "devicememory.h"

namespace Lumos
{
    struct Device;
    struct Buffer
    {
        VkBuffer m_handle = VK_NULL_HANDLE;
        DeviceMemory m_memory;
        VkDeviceSize m_size = 0;
        void* m_mappeddata = nullptr;
    };

    [[nodiscard]] bool createBuffer(Device& device,
                                    Buffer& buffer,
                                    VkDeviceSize buffersize,
                                    VkBufferUsageFlags usageflags,
                                    VkMemoryPropertyFlags properties);

    void destroyBuffer(Device& device, Buffer& buffer);

    template<std::ranges::contiguous_range R>
    void write(const Buffer& buffer, const R& data, VkDeviceSize offset = 0) {
        const auto bytes = std::ranges::size(data) * sizeof(std::ranges::range_value_t<R>);
        if (bytes == 0) {
            return;
        }
        assert(buffer.m_mappeddata && "Buffer is not host visible");
        assert(offset + bytes <= buffer.m_size && "Write past the end of the size");
        std::memcpy(static_cast<std::byte*>(buffer.m_mappeddata) + offset, std::ranges::data(data), bytes);
    }

    template<typename T>
    [[nodiscard]] std::span<T> mappedSpan(const Buffer& buffer, size_t count) {
        static_assert(std::is_trivially_copy_assignable_v<T>, "Must be trivially copyable");
        assert(buffer.m_mappeddata && "Buffer is not host visible");
        assert(count* sizeof(T) <= buffer.m_size && "Span past the end of buffer");
        return { static_cast<T*>(buffer.m_mappeddata), count };
    }
} //namespace Lumos
