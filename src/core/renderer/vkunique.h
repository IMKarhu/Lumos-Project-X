#pragma once
#include <vulkan/vulkan.h>
#include <utility>
#include <expected>

namespace Lumos
{
    template<typename Handle, auto DestroyFunc>
    class VkUnique
    {
    public:
        VkUnique() = default;
        VkUnique(VkDevice device, Handle handle)
            : m_device(device)
            , m_handle(handle) {}

        ~VkUnique() { reset(); }

        VkUnique(const VkUnique& other) = delete;
        VkUnique& operator=(const VkUnique& other) = delete;

        VkUnique(VkUnique&& other) noexcept
            : m_device(other.m_device)
            , m_handle(std::exchange(other.m_handle, VK_NULL_HANDLE)) {}

        VkUnique& operator=(VkUnique&& other) noexcept
        {
            if (this != &other) {
                reset();
                m_device = other.m_device;
                m_handle = std::exchange(other.m_handle, VK_NULL_HANDLE);
            }
            return *this;
        }

        void reset()
        {
            if (m_handle != VK_NULL_HANDLE) {
                DestroyFunc(m_device, m_handle, nullptr);
                m_handle = VK_NULL_HANDLE;
            }
        }

        [[nodiscard]] Handle handle() const noexcept
        {
            return m_handle;
        }

        [[nodiscard]] const Handle* handlePtr() const noexcept
        {
            return &m_handle;
        }

        explicit operator bool() const noexcept
        {
            return m_handle != VK_NULL_HANDLE;
        }

    private:
        VkDevice m_device = VK_NULL_HANDLE;
        Handle m_handle = VK_NULL_HANDLE;
    };

    template<auto DestroyFunc, typename Info, typename Handle>
    std::expected<VkUnique<Handle, DestroyFunc>, VkResult>
    createUnique(VkDevice device,
            VkResult (VKAPI_PTR* createfn)(VkDevice, const Info* info, const VkAllocationCallbacks* allocallback, Handle* handle),
            const Info& info)
    {
        Handle handle = VK_NULL_HANDLE;
        if (const VkResult result = createfn(device, &info, nullptr, &handle); result != VK_SUCCESS) {
            return std::unexpected(result);
        }
        return VkUnique<Handle, DestroyFunc>(device, handle);
    }

    using UniqueSemaphore = VkUnique<VkSemaphore, vkDestroySemaphore>;
    using UniqueFence = VkUnique<VkFence, vkDestroyFence>;
    using UniqueDescriptorSetLayout = VkUnique<VkDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
    using UniqueDescriptorPool = VkUnique<VkDescriptorPool, vkDestroyDescriptorPool>;
    using UniqueCommandPool = VkUnique<VkCommandPool, vkDestroyCommandPool>;
    using UniqueBuffer = VkUnique<VkBuffer, vkDestroyBuffer>;
    using UniqueDeviceMemory = VkUnique<VkDeviceMemory, vkFreeMemory>;
    using UniqueImage = VkUnique<VkImage, vkDestroyImage>;
    using UniqueImageView = VkUnique<VkImageView, vkDestroyImageView>;
    using UniqueSampler = VkUnique<VkSampler, vkDestroySampler>;
    using UniqueQueryPool = VkUnique<VkQueryPool, vkDestroyQueryPool>;
}
