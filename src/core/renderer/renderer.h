#pragma once
#include <cstdint>
#include <vector>
#include <memory>
#include <optional>

#include "rendererconfig.h"
#include "renderdata.h"
#include "engine/logging.h"
#include "vkunique.h"
#include "buffer.h"
#include "image.h"
#include "sampler.h"
#include "renderstats.h"
#include "gputimer.h"
#include "memorystats.h"
#include <vulkan/vulkan.h>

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
        uint32_t queuefamily;
        VkQueue queue;
        uint32_t imagecount;
        VkFormat colorformat;
        VkFormat uiformat;
        VkFormat depthformat;
    };
    /*
     * Forward declarations
     */
    class Window;
    class Device;
    class SwapChain;
    class GraphicsPipeline;
    class Overlay;

    class Renderer
    {
    public:
        /*
         * RendererConfig, configures app name, framesinflight, and wether validation layers are active
         */
        explicit Renderer(Window& window, const RendererConfig& config = {});
        ~Renderer();
        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;

        RenderStats render(const RenderData& renderdata);
        void waitIdle();
        void windowResized(bool resized);
        bool initialized() const;
        void cleanup();
        uint32_t registerTexture(const Image& image);
        uint32_t registerSampler(VkSampler sampler);
        VulkanCtx context() const;
        void setOverlay(Overlay* overlay);
        void setvSync(bool enabled);
        bool vsync() const;
        const DeviceMemoryStats& memoryStats() const;

        std::expected<Image, VkResult> createImage(const ImageDescription& desc);
        std::expected<Buffer, VkResult> createStagingBuffer(VkDeviceSize bufsize, void* data);
        /*
         * gets a sampler from cache if it exists.
         * otherwise creates a sampler, and stores it into a cache
         * sampler get from cache are non owned by resource.
         */
        std::expected<VkSampler, VkResult> getOrCreate(const SamplerDescription& desc);
        void transitionImageLayout(VkImage image,
                                   VkFormat format,
                                   VkImageLayout oldlayout,
                                   VkImageLayout newlayout);
        void transitionImageLayout(const Image& image,
                                   VkImageLayout oldlayout,
                                   VkImageLayout newlayout);
        void copyBufferToImage(const Buffer& buffer, const Image& image, uint32_t levelcount, std::span<const VkDeviceSize> leveloffsets);
    private:
        bool beginFrame(RenderStats& stats);
        void endFrame(RenderStats& stats);
        void beginSwapchainRendering(VkCommandBuffer cmdbuf);
        void endSwapchainRendering(VkCommandBuffer cmdbuf);
        void transitionImage(VkCommandBuffer cmdbuf, VkImage image,
                             VkImageAspectFlags aspect,
                             VkImageLayout oldlayout, VkImageLayout newlayout,
                             VkPipelineStageFlags2 stagesrc, VkPipelineStageFlags2 stagedst,
                             VkAccessFlags2 accesssrc, VkAccessFlags2 accessdst);
        void transitionImage(VkCommandBuffer cmdbuf, Image& image,
                             VkImageAspectFlags aspect,
                             VkImageLayout oldlayout, VkImageLayout newlayout,
                             VkPipelineStageFlags2 stagesrc, VkPipelineStageFlags2 stagedst,
                             VkAccessFlags2 accesssrc, VkAccessFlags2 accessdst);

        void recordCommands(VkCommandBuffer cmdbuf, const RenderData& renderdata, RenderStats& stats);
        void prepareFrame(VkCommandBuffer cmdbuf, const RenderData& renderdata);
        VkCommandBuffer currentCommandBuffer() const;
        VkCommandBuffer beginSingleTimeCommands();
        void endSingleTimeCommands(VkCommandBuffer cmdbuf);
        [[nodiscard]] VkResult createCommandPools();
        void createCommandBuffers();
        [[nodiscard]] VkResult createSyncObjects();
        [[nodiscard]] VkResult createCameraBuffers();
        [[nodiscard]] VkResult createCameraSetLayout();
        [[nodiscard]] VkResult createDescriptorPool();
        bool allocateCameraDescriptors();
        void updateCameraSets();
        void recreateSwapchain();
        void createCubeMesh();
        void createCubePipeline();
        void createDebugPipeline();
        std::expected<Buffer, VkResult> createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
        void copyBuffer(Buffer& src, Buffer& dst, VkDeviceSize size);
        void applyPendingVsync();
        Window& m_window;
        ConsoleLogger m_consolelogger;
        std::unique_ptr<Device> m_device;
        std::unique_ptr<SwapChain> m_swapchain;
        RendererConfig m_config;
        std::unique_ptr<SamplerCache> m_samplercache;
        Overlay* m_overlay = nullptr;
        bool m_initialized = false;
        bool m_framebufferresized = false;
        bool m_framestarted = false;
        std::optional<bool> m_pendingvsync;
        GpuTimer m_gputimer;
        GpuTimer::Results m_lastResults{};

        uint32_t m_frameindex = 0;
        uint32_t m_imageindex = 0;
        static constexpr uint32_t MAXMESHINSTANCES = 10000;
        static constexpr uint32_t MAXDEBUGVERTICES = 65536;
        static constexpr uint32_t MAXBINDLESSTEXTURES = 1024;
        static constexpr uint32_t MAXBINDLESSSAMPLERS = 16;

        //current frame data
        struct FrameData
        {
            VkCommandBuffer cmdbuf = VK_NULL_HANDLE;
            UniqueSemaphore imageavailablesemaphore;
            UniqueFence inflightfence;
            Buffer camerabuffer;
            Buffer meshinstancebuffer;
            Buffer debugvertexbuffer;
        };
        std::vector<FrameData> m_framedata;
        UniqueCommandPool m_commandpool;

        struct CameraUBO
        {
            glm::mat4 view = glm::mat4(1.0f);
            glm::mat4 proj = glm::mat4(1.0f);
            glm::mat4 viewproj = glm::mat4(1.0f);
            glm::mat4 invviewproj = glm::mat4(1.0f);
            glm::vec4 position;
        };
        UniqueDescriptorSetLayout m_camerasetlayout;
        UniqueDescriptorPool m_descriptorpool;
        std::vector<VkDescriptorSet> m_camerasets;
        UniqueDescriptorPool m_bindlesspool;
        uint32_t m_nexttextureidx = 0;
        std::vector<VkSampler> m_bindlesssamplers;

        UniqueDescriptorSetLayout m_meshinstancesetlayout; // one storage buffer with the per-instance data
        std::vector<VkDescriptorSet> m_meshinstancesets;

        UniqueDescriptorSetLayout m_texturelayout;
        VkDescriptorSet m_textureset;

        VkFormat m_depthformat = VK_FORMAT_UNDEFINED;
        Image m_depthimage;

        Buffer m_cubevertexbuffer;
        Buffer m_cubeindexbuffer;
        uint32_t m_cubeindexcount = 0;
        std::unique_ptr<GraphicsPipeline> m_cubepipeline;
        std::unique_ptr<GraphicsPipeline> m_debugpipeline;
        uint32_t m_debugvertexcount = 0;

    };
} //namespace Lumos
