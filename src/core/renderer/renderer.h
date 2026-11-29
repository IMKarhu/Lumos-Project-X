#pragma once
#include <cstdint>
#include <vector>
#include <memory>

#include "rendererconfig.h"
#include "renderdata.h"
#include "engine/logging.h"
#include <vulkan/vulkan.h>

namespace Lumos
{
    /*
     * Forward declarations
     */
    class Window;
    class Device;
    class SwapChain;
    class Buffer;
    class Image;
    class Sampler;
    class GraphicsPipeline;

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

        void render(const RenderData& renderdata);
        void waitIdle();
        void windowResized(bool resized);
        bool initialized() const;
        void cleanup();
        void setTexture(const Image& image, const Sampler& sampler);

        std::unique_ptr<Image> createImage(uint32_t width, uint32_t height);
        std::unique_ptr<Buffer> createBuffer(VkDeviceSize bufsize, void* data);
        std::unique_ptr<Sampler> createSampler();
        void transitionImageLayout(VkImage image,
                                   VkFormat format,
                                   VkImageLayout oldlayout,
                                   VkImageLayout newlayout);
        void copyBufferToImage(Buffer& buffer, VkImage image, uint32_t width, uint32_t height);

        // bool stenchilComponent(VkFormat format);
        // void copyBuffers(Buffer& srcBuffer, Buffer& dstBuffer, VkDeviceSize size);

        // VkSemaphore createSemaphore();

    private:
        bool beginFrame();
        void endFrame();
        void beginSwapchainRendering(VkCommandBuffer cmdbuf);
        void endSwapchainRendering(VkCommandBuffer cmdbuf);
        void transitionImage(VkCommandBuffer cmdbuf, VkImage image,
                             VkImageAspectFlags aspect,
                             VkImageLayout oldlayout, VkImageLayout newlayout,
                             VkPipelineStageFlags2 stagesrc, VkPipelineStageFlags2 stagedst,
                             VkAccessFlags2 accesssrc, VkAccessFlags2 accessdst);
        void recordCommands(VkCommandBuffer cmdbuf, const RenderData& renderdata);
        void prepareFrame(VkCommandBuffer cmdbuf, const RenderData& renderdata);
        VkCommandBuffer currentCommandBuffer() const;
        VkCommandBuffer beginSingleTimeCommands();
        void endSingleTimeCommands(VkCommandBuffer cmdbuf);
        void createCommandPools();
        void createCommandBuffers();
        void createSyncObjects();
        void createCameraBuffers();
        void createCameraSetLayout();
        void createDescriptorPool();
        void allocateCameraDescriptors();
        void updateCameraSets();
        void recreateSwapchain();
        void createCubeMesh();
        void createCubePipeline();
        void createDebugPipeline();
        std::unique_ptr<Buffer> createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
        void copyBuffer(Buffer& src, Buffer& dst, VkDeviceSize size);
        //temp
        void updateTextureDescriptor(VkImageView imageview, VkSampler sampler);
        Window& m_window;
        ConsoleLogger m_consolelogger;
        std::unique_ptr<Device> m_device;
        std::unique_ptr<SwapChain> m_swapchain;
        RendererConfig m_config;
        bool m_initialized = false;
        bool m_framebufferresized = false;
        bool m_framestarted = false;
        uint32_t m_frameindex = 0;
        uint32_t m_imageindex = 0;
        static constexpr uint32_t MAXENTITIES = 10000;
        static constexpr uint32_t MAXMESHINSTANCES = 10000;
        static constexpr uint32_t MAXDEBUGVERTICES = 65536;

        //current frame data
        struct FrameData
        {
            VkCommandBuffer cmdbuf = VK_NULL_HANDLE;
            VkSemaphore imageavailablesemaphore = VK_NULL_HANDLE;
            VkFence inflightfence = VK_NULL_HANDLE;
            std::unique_ptr<Buffer> camerabuffer;
            std::unique_ptr<Buffer> entitybuffer;
            std::unique_ptr<Buffer> meshinstancebuffer;
            std::unique_ptr<Buffer> debugvertexbuffer;
        };
        std::vector<VkSemaphore> m_renderfinishedsemaphore;
        std::vector<FrameData> m_framedata;
        VkCommandPool m_commandpool = VK_NULL_HANDLE;

        struct CameraUBO
        {
            glm::mat4 view = glm::mat4(1.0f);
            glm::mat4 proj = glm::mat4(1.0f);
            glm::mat4 viewproj = glm::mat4(1.0f);
            glm::mat4 invviewproj = glm::mat4(1.0f);
            glm::vec4 position;
        };
        VkDescriptorSetLayout m_camerasetlayout = VK_NULL_HANDLE;
        VkDescriptorPool m_descriptorpool = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet> m_camerasets;
        std::unique_ptr<GraphicsPipeline> m_defaultpipeline;

        VkDescriptorSetLayout m_entitysetlayout = VK_NULL_HANDLE;
        std::vector<VkDescriptorSet> m_entityset;
        std::vector<VkDescriptorSet> m_meshinstancesets; // same layout as m_entitysetlayout (one storage buffer)

        VkDescriptorSetLayout m_texturelayout = VK_NULL_HANDLE;
        VkDescriptorSet m_textureset;

        std::unique_ptr<GraphicsPipeline> m_grid2dpipeline;
        GridPushConstant m_gridpush;

        VkFormat m_depthformat = VK_FORMAT_UNDEFINED;
        std::unique_ptr<Image> m_depthimage;

        std::unique_ptr<Buffer> m_cubevertexbuffer;
        std::unique_ptr<Buffer> m_cubeindexbuffer;
        uint32_t m_cubeindexcount = 0;
        std::unique_ptr<GraphicsPipeline> m_cubepipeline;
        std::unique_ptr<GraphicsPipeline> m_debugpipeline;
        uint32_t m_debugvertexcount = 0;

    };
} //namespace Lumos
