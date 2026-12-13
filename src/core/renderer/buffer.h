#pragma once
#include <expected>
#include <ranges>
#include <cassert>
#include <cstring>
#include <cstddef>
#include <vulkan/vulkan.h>

#include "vkunique.h"
#include "devicememory.h"

namespace Lumos
{
    class Device;
    class Buffer
    {
    public:
        static std::expected<Buffer, VkResult> create(Device& device,
                                                      VkDeviceSize buffersize,
                                                      VkBufferUsageFlags usageflags,
                                                      VkMemoryPropertyFlags properties);

        Buffer() = default;
        Buffer(Buffer&& other) noexcept = default;
        Buffer& operator=(Buffer&& other) noexcept = default;

        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;

        [[nodiscard]] VkBuffer buffer() const noexcept;
        [[nodiscard]] VkDeviceSize bufferSize() const noexcept;
        [[nodiscard]] void* mappeddata() const noexcept;

        template<std::ranges::contiguous_range R>
        void write(const R& data, VkDeviceSize offset = 0) {
            const auto bytes = std::ranges::size(data) * sizeof(std::ranges::range_value_t<R>);
            if (bytes == 0) {
                return;
            }
            assert(m_mappeddata && "Buffer is not host visible");
            assert(offset + bytes <= m_size && "Write past the end of the size");
            std::memcpy(static_cast<std::byte*>(m_mappeddata) + offset, std::ranges::data(data), bytes);
        }


    private:
        Buffer(DeviceMemory memory,
               UniqueBuffer buffer,
               VkDeviceSize buffersize,
               void* mappeddata);

        DeviceMemory m_buffermemory;
        UniqueBuffer m_buffer;
        VkDeviceSize m_size = 0;
        void* m_mappeddata = nullptr;
    };
} //namespace Lumos
