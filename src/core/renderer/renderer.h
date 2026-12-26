#pragma once
#include <optional>
#include <span>
#include <vulkan/vulkan.h>

#include "types.h"
#include "device.h"
#include "swapchain.h"
#include "rendererconfig.h"
#include "renderdata.h"
#include "pipeline.h"
#include "memory/arena.h"
#include "buffer.h"
#include "image.h"
#include "sampler.h"
#include "renderstats.h"
#include "gputimer.h"

namespace Lumos
{
    /*
     * basically only overlay uses this
     */
    struct VulkanCtx
    {
        VkInstance instance;
        VkPhysicalDevice pdevice;
        VkDevice device;
        u32 queuefamily;
        VkQueue queue;
        u32 imagecount;
        VkFormat colorformat;
        VkFormat uiformat;
        VkFormat depthformat;
    };
    /*
     * Forward declarations
     */
    struct Window;
    class Overlay;

    struct FrameData
    {
        VkCommandBuffer cmdbuf = VK_NULL_HANDLE;
        VkSemaphore imageavailablesemaphore = VK_NULL_HANDLE;
        VkFence inflightfence = VK_NULL_HANDLE;
        Buffer camerabuffer;
        Buffer meshinstancebuffer;
        Buffer debugvertexbuffer;
    };

    struct Renderer
    {
        Window* m_window = nullptr;
        Overlay* m_overlay = nullptr;
        Allocators::Arena* m_swapchainarena = nullptr;
        Allocators::Arena* m_scratch = nullptr;

        RendererConfig m_config;
        Device m_device;
        SwapChain m_swapchain;
        SamplerCache m_samplercache;
        GpuTimer m_gputimer;
        GpuTimes m_gpuresults{};

        bool m_failed = false; // if something breaks, engine should stop
        bool m_framebufferresized = false;
        std::optional<bool> m_pendingvsync;
        u32 m_frameindex = 0;
        u32 m_imageindex = 0;

        std::span<FrameData> m_framedata;
        std::span<VkDescriptorSet> m_camerasets;
        std::span<VkDescriptorSet> m_meshinstancesets;
        VkCommandPool m_commandpool = VK_NULL_HANDLE;

        VkDescriptorPool m_descriptorpool = VK_NULL_HANDLE;
        VkDescriptorPool m_bindlesspool = VK_NULL_HANDLE;
        VkDescriptorSetLayout m_camerasetlayout = VK_NULL_HANDLE;
        VkDescriptorSetLayout m_meshinstancesetlayout = VK_NULL_HANDLE;
        VkDescriptorSetLayout m_texturesetlayout = VK_NULL_HANDLE;
        VkDescriptorSet m_textureset = VK_NULL_HANDLE;
        u32 m_nexttextureidx = 0;
        std::span<VkSampler> m_bindlesssamplers;
        u32 m_bindlesssamplercount = 0;

        VkFormat m_depthformat = VK_FORMAT_UNDEFINED;
        Image m_depthimage;

        Buffer m_cubevertexbuffer;
        Buffer m_cubeindexbuffer;
        u32 m_cubeindexcount = 0;
        u32 m_cubecount = 0;
        u32 m_debugvertexcount = 0;
        Pipeline m_cubepipeline;
        Pipeline m_debugpipeline;
    };

    [[nodiscard]] bool createRenderer(Renderer& renderer, Window& window, const RendererConfig& config, Allocators::Arena& arena, Allocators::Arena& swapchainarena, Allocators::Arena& scratch);
    void destroyRenderer(Renderer& renderer);

    RenderStats renderFrame(Renderer& renderer, const RenderData& renderdata);
    void requestVsync(Renderer& renderer, bool enabled);
    VulkanCtx vulkanContext(const Renderer& renderer);
    void vulkanWaitIdle(Renderer& renderer);

    u32 registerTexture(Renderer& renderer, const Image& image);
    u32 registerSampler(Renderer& renderer, VkSampler sampler);

    [[nodiscard]] bool createStagingBuffer(Device& device, Buffer& buffer, VkDeviceSize buffersize, const void* data);
    void transitionImageLayout(Renderer& renderer, const Image& image, VkImageLayout oldlayout, VkImageLayout newlayout);
    void copyBufferToImage(Renderer& renderer, const Buffer& buffer, const Image& image, u32 levelcount, std::span<const VkDeviceSize> leveloffsets);
} //namespace Lumos
