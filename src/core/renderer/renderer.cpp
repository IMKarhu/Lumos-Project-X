#include "renderer.h"
#include <stdexcept>
#include <cstring>
#include <array>
#include <algorithm>
#include <cstddef>
#include <span>
#include <filesystem>

#include "windowing/window.h"
#include "device.h"
#include "swapchain.h"
#include "buffer.h"
#include "image.h"
#include "sampler.h"
#include "pipeline.h"
#include "errorcheck.h"
#include "math/projection.h"
#include "pipelinebuilder.h"
#include "vertex.h"
#include "primitives.h"
#include "engine/overlay.h"
#include "engine/scopedtimer.h"
#include <glm/gtc/matrix_transform.hpp>

namespace Lumos
{
    namespace
    {
        // compiled shaders live in the build tree, see LUMOS_SHADER_DIR in core/CMakeLists.txt
        std::filesystem::path shaderPath(const char* name)
        {
            return std::filesystem::path(LUMOS_SHADER_DIR) / name;
        }
    }

    Renderer::Renderer(Window& window, const RendererConfig& config)
        : m_window(window)
        , m_config(config)
    {
        m_device = std::make_unique<Device>(window, config);
        if (!m_device->initialized()) {
            m_initialized = false;
            return;
        }
        m_swapchain = std::make_unique<SwapChain>(*m_device, window, config);
        if (!m_swapchain->initialized()) {
            m_initialized = false;
            return;
        }
        m_samplercache = std::make_unique<SamplerCache>(*m_device);

        m_depthformat = m_device->depthformat();
        bool success = createImage(*m_device,
                                 m_depthimage, {
                .width = m_swapchain->extent().width,
                .height = m_swapchain->extent().height,
                .format = m_depthformat,
                .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL
                });
        if (!success) {
            LS_LOG_ERROR(m_consolelogger, "failed to create depth image");
            m_initialized = false;
            return;
        }

        if (!createCommandPools()) {
            m_initialized = false;
            return;
        }

        /*
         * these can fail as well.
         * come up with a something to handle it
         */
        createCommandBuffers();

        m_gputimer.create(*m_device, m_config.framesinflight);
        if (!m_gputimer.enabled()) {
            LS_LOG_INFO(m_consolelogger, "GPU Timing disabled");
        }

        if (!createSyncObjects()) {
            m_initialized = false;
            return;
        }

        /*
         * no error check in buffer creation yet
         * will need to make them as some point
         */
        if (!createCameraBuffers()) {
            m_initialized = false;
            return;
        }

        if (!createCameraSetLayout()) {
            m_initialized = false;
            return;
        }

        if (!createDescriptorPool()) {
            m_initialized = false;
            return;
        }

        if (!allocateCameraDescriptors()) {
            m_initialized = false;
            return;
        }

        updateCameraSets();

        createCubeMesh();
        createCubePipeline();
        createDebugPipeline();
        m_initialized = true;
    }

    Renderer::~Renderer()
    {
        cleanup();
    }

    void Renderer::cleanup()
    {
        VkDevice device = m_device->device();
        for (auto& data : m_framedata) {
            destroyBuffer(*m_device, data.camerabuffer);
            destroyBuffer(*m_device, data.debugvertexbuffer);
            destroyBuffer(*m_device, data.meshinstancebuffer);
        }
        destroyBuffer(*m_device, m_cubevertexbuffer);
        destroyBuffer(*m_device, m_cubeindexbuffer);
        destroyImage(*m_device, m_depthimage);
        for (auto& data : m_framedata) {
            vkDestroySemaphore(device, data.imageavailablesemaphore, nullptr);
            vkDestroyFence(device, data.inflightfence, nullptr);
        }
        vkDestroyDescriptorPool(device, m_bindlesspool, nullptr);
        vkDestroyDescriptorPool(device, m_descriptorpool, nullptr);
        vkDestroyDescriptorSetLayout(device, m_camerasetlayout, nullptr);
        vkDestroyDescriptorSetLayout(device, m_meshinstancesetlayout, nullptr);
        vkDestroyDescriptorSetLayout(device, m_texturelayout, nullptr);
        vkDestroyCommandPool(device, m_commandpool, nullptr);
    }

    u32 Renderer::registerTexture(const Image& image)
    {
        const u32 index = m_nexttextureidx++;
        VkDescriptorImageInfo info {
            .imageView = image.m_view,
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        };
        VkWriteDescriptorSet write {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = m_textureset,
            .dstBinding = 1,
            .dstArrayElement = index,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
            .pImageInfo = &info
        };
        vkUpdateDescriptorSets(m_device->device(), 1, &write, 0, nullptr);
        return index;
    }

    u32 Renderer::registerSampler(VkSampler sampler)
    {
        if (auto it = std::ranges::find(m_bindlesssamplers, sampler);
                it != m_bindlesssamplers.end()) {
            return static_cast<u32>(it - m_bindlesssamplers.begin());
        }
        const u32 index = static_cast<u32>(m_bindlesssamplers.size());
        m_bindlesssamplers.push_back(sampler);
        VkDescriptorImageInfo info {
            .sampler = sampler
        };

        VkWriteDescriptorSet write {
           .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
           .dstSet = m_textureset,
           .dstBinding = 0,
           .dstArrayElement = index,
           .descriptorCount = 1,
           .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
           .pImageInfo = &info
        };
        vkUpdateDescriptorSets(m_device->device(), 1, &write, 0, nullptr);
        return index;
    }

    VulkanCtx Renderer::context() const
    {
        return {
            .instance = m_device->instance(),
            .pdevice = m_device->pdevice(),
            .device = m_device->device(),
            .queuefamily = m_device->findQueueFamilies(m_device->pdevice()).graphicsFamily.value(),
            .queue = m_device->graphicsQueue(),
            .imagecount = static_cast<u32>(m_swapchain->images().size()),
            .colorformat = m_swapchain->imageformat(),
            .uiformat = m_swapchain->uiformat(),
            .depthformat = m_depthformat
        };
    }

    void Renderer::setOverlay(Overlay* overlay)
    {
        m_overlay = overlay;
    }

    void Renderer::setvSync(bool enabled)
    {
        if (enabled != m_config.vsync) {
            m_pendingvsync = enabled;
        }
    }

    bool Renderer::vsync() const
    {
        return m_config.vsync;
    }

    const DeviceMemoryStats& Renderer::memoryStats() const
    {
        return m_device->memoryStats();
    }

    Device& Renderer::device()
    {
        return *m_device;
    }

    // std::expected<Image, VkResult> Renderer::createImage(const ImageDescription& desc)
    // {
    //     auto image = Image::create(*m_device, desc);
    //     if (!image) {
    //         return std::unexpected(image.error());
    //     }
    //     return image;
    // }

    bool Renderer::createStagingBuffer(Buffer& buffer, VkDeviceSize bufsize, void* data)
    {
        if (!createBuffer(*m_device, buffer, bufsize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
            return false;
        }
        write(buffer, std::span(static_cast<const std::byte*>(data), bufsize));
        return true;
    }

    std::expected<VkSampler, VkResult> Renderer::getOrCreate(const SamplerDescription& desc)
    {
        return m_samplercache->get(desc);
    }

    void Renderer::transitionImageLayout(VkImage image,
            VkFormat format, VkImageLayout oldlayout, VkImageLayout newlayout)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        VkImageMemoryBarrier barrier {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = 0,
            .dstAccessMask = 0,
            .oldLayout = oldlayout,
            .newLayout = newlayout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image,
            .subresourceRange {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
        };
        VkPipelineStageFlags sourcestage;
        VkPipelineStageFlags destinationstage;
        if (oldlayout == VK_IMAGE_LAYOUT_UNDEFINED &&
            newlayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            sourcestage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationstage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        } else if (oldlayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                   newlayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

            sourcestage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            destinationstage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        } else {
            throw std::invalid_argument("unsupported layout transition!");
        }
        vkCmdPipelineBarrier(cmdbuf,
                             sourcestage, destinationstage,
                             0,
                             0, nullptr,
                             0, nullptr,
                             1, &barrier);
        endSingleTimeCommands(cmdbuf);
    }

    void Renderer::transitionImageLayout(const Image& image,
                                         VkImageLayout oldlayout,
                                         VkImageLayout newlayout)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        VkImageMemoryBarrier barrier {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = 0,
            .dstAccessMask = 0,
            .oldLayout = oldlayout,
            .newLayout = newlayout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image.m_handle,
            .subresourceRange = fullrange(image)
        };
        VkPipelineStageFlags sourcestage;
        VkPipelineStageFlags destinationstage;
        if (oldlayout == VK_IMAGE_LAYOUT_UNDEFINED &&
            newlayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            sourcestage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            destinationstage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        } else if (oldlayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                   newlayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

            sourcestage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            destinationstage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        } else {
            throw std::invalid_argument("unsupported layout transition!");
        }
        vkCmdPipelineBarrier(cmdbuf,
                             sourcestage, destinationstage,
                             0,
                             0, nullptr,
                             0, nullptr,
                             1, &barrier);
        endSingleTimeCommands(cmdbuf);
    }


    void Renderer::copyBufferToImage(const Buffer& buffer, const Image& image, u32 levelcount, std::span<const VkDeviceSize> leveloffsets)
    {
        const ImageDescription& desc = image.m_description;
        assert(levelcount <= desc.miplevels);
        assert(leveloffsets.size() == levelcount);

        std::vector<VkBufferImageCopy> regions;
        regions.reserve(levelcount);
        for (u32 i = 0; i < levelcount; ++i) {
            regions.push_back({
                    .bufferOffset = leveloffsets[i],
                    .bufferRowLength = 0,
                    .bufferImageHeight = 0,
                    .imageSubresource {
                        .aspectMask = desc.aspect,
                        .mipLevel = i,
                        .baseArrayLayer = 0,
                        .layerCount = desc.arraylayers
                    },
                    .imageOffset = {0, 0, 0},
                    .imageExtent = {
                        .width = std::max(1u, desc.width >> i),
                        .height = std::max(1u, desc.height >> i),
                        .depth = 1
                    }
            });
        }
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        vkCmdCopyBufferToImage(cmdbuf,
                               buffer.m_handle,
                               image.m_handle,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<u32>(regions.size()),
                               regions.data());
        endSingleTimeCommands(cmdbuf);
    }

    RenderStats Renderer::render(const RenderData& renderdata)
    {
        RenderStats stats{};
        applyPendingVsync();
        if (!beginFrame(stats)) {
            return stats;
        }
        {
            ScopedTimer timer(stats.preparems);
            prepareFrame(currentCommandBuffer(), renderdata);
        }
        {
            ScopedTimer timer(stats.recordms);
            recordCommands(currentCommandBuffer(), renderdata, stats);
        }
        endFrame(stats);

        stats.gpuvalid = m_gputimer.enabled();
        stats.gpuframes = m_lastResults[static_cast<size_t>(Scope::Frame)];
        stats.gpuscenes = m_lastResults[static_cast<size_t>(Scope::Scene)];
        stats.gpuuims = m_lastResults[static_cast<size_t>(Scope::Ui)];
        return stats;
    }

    void Renderer::waitIdle()
    {
        vkDeviceWaitIdle(m_device->device());
    }

    void Renderer::windowResized(bool resized)
    {
        m_framebufferresized = resized;
    }

    bool Renderer::initialized() const
    {
        return m_initialized;
    }

    /*************************/
    /*********PRIVATE*********/
    /*************************/

    bool Renderer::beginFrame(RenderStats& stats)
    {
        auto& frame = m_framedata[m_frameindex];
        {
            ScopedTimer timer(stats.fencems);
            VkCheck(vkWaitForFences(m_device->device(), 1, &frame.inflightfence, VK_TRUE, UINT64_MAX));
        }
        m_gputimer.collect(m_device->device(), m_frameindex, m_lastResults);

        VkResult result;
        {
            ScopedTimer timer(stats.acquirems);
            result = vkAcquireNextImageKHR(m_device->device(),
                    m_swapchain->swapchain(),
                    UINT64_MAX,
                    frame.imageavailablesemaphore,
                    VK_NULL_HANDLE,
                    &m_imageindex);
        }
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            LS_LOG_INFO(m_consolelogger, "swapchain out of date");
            recreateSwapchain();
            return false;
        }
        else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
        {
            throw std::runtime_error("Failed to get swapchain image!\n");
        }

        VkCheck(vkResetCommandBuffer(frame.cmdbuf, 0));
        VkCommandBufferBeginInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkCheck(vkBeginCommandBuffer(frame.cmdbuf, &info));
        m_framestarted = true;
        return true;
    }

    void Renderer::endFrame(RenderStats& stats)
    {
        auto& frame = m_framedata[m_frameindex];
        std::array<VkSemaphore, 1> signalSemaphores = {
            m_swapchain->renderfinishedsemaphores()[m_imageindex].handle()
        };
        {
            ScopedTimer timer(stats.submitms);
            VkCheck(vkEndCommandBuffer(frame.cmdbuf));
            VkSubmitInfo submitinfo{};
            submitinfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            VkSemaphore waitSemaphores[] = { frame.imageavailablesemaphore };
            VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
            submitinfo.waitSemaphoreCount = 1;
            submitinfo.pWaitSemaphores = waitSemaphores;
            submitinfo.pWaitDstStageMask = waitStages;
            submitinfo.commandBufferCount = 1;
            submitinfo.pCommandBuffers = &frame.cmdbuf;
            submitinfo.signalSemaphoreCount = 1;
            submitinfo.pSignalSemaphores = signalSemaphores.data();

            VkCheck(vkResetFences(m_device->device(), 1, &frame.inflightfence));

            VkCheck(vkQueueSubmit(m_device->graphicsQueue(), 1, &submitinfo, frame.inflightfence));
        }

        {
            ScopedTimer timer(stats.presentms);
            VkPresentInfoKHR presentinfo{};
            presentinfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
            presentinfo.waitSemaphoreCount = 1;
            presentinfo.pWaitSemaphores = signalSemaphores.data();
            VkSwapchainKHR swapChains[] = { m_swapchain->swapchain() };
            presentinfo.swapchainCount = 1;
            presentinfo.pSwapchains = swapChains;
            presentinfo.pImageIndices = &m_imageindex;
            presentinfo.pResults = nullptr;

            VkResult res = vkQueuePresentKHR(m_device->presentQueue(), &presentinfo);
            if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR || m_framebufferresized) {
                LS_LOG_INFO(m_consolelogger, "swapchain out of date, suboptimal or framebuffer was resized");
                recreateSwapchain();
            }
            else if (res != VK_SUCCESS) {
                throw std::runtime_error("failed to present swapchain image");
            }
        }
        m_framestarted = false;
        m_frameindex = (m_frameindex + 1) % m_config.framesinflight;
    }

    void Renderer::beginSwapchainRendering(VkCommandBuffer cmdbuf)
    {
        VkRenderingAttachmentInfo attachmentinfo {
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = m_swapchain->imageviews()[m_imageindex],
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue {
                .color = {0.1f, 0.1f, 0.1f, 1.0f}
            }
        };

        VkRenderingAttachmentInfo depthinfo {
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = m_depthimage.m_view,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .clearValue {
                .depthStencil = { 1.0f, 0 }
            }
        };

        VkRenderingInfoKHR renderinfo{};
        renderinfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR;
        renderinfo.renderArea = {.offset = {0, 0}, .extent = m_swapchain->extent()};
        renderinfo.layerCount = 1;
        renderinfo.colorAttachmentCount = 1;
        renderinfo.pColorAttachments = &attachmentinfo;
        renderinfo.pDepthAttachment = &depthinfo;

        vkCmdBeginRendering(cmdbuf, &renderinfo);

        u32 width = static_cast<f32>(m_swapchain->extent().width);
        u32 height = static_cast<f32>(m_swapchain->extent().height);
        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = width;
        viewport.height = height;
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmdbuf, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = { 0, 0 };
        scissor.extent = {width, height};
        vkCmdSetScissor(cmdbuf, 0, 1, &scissor);
    }
    
    void Renderer::endSwapchainRendering(VkCommandBuffer cmdbuf)
    {
        vkCmdEndRendering(cmdbuf);
    }

    void Renderer::transitionImage(VkCommandBuffer cmdbuf, VkImage image,
                                   VkImageAspectFlags aspect,
                                   VkImageLayout oldlayout, VkImageLayout newlayout,
                                   VkPipelineStageFlags2 stagesrc, VkPipelineStageFlags2 stagedst,
                                   VkAccessFlags2 accesssrc, VkAccessFlags2 accessdst)
    {                               
        VkImageMemoryBarrier2 barrier {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = stagesrc,
            .srcAccessMask = accesssrc,
            .dstStageMask = stagedst,
            .dstAccessMask = accessdst,
            .oldLayout = oldlayout,
            .newLayout = newlayout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image,
            .subresourceRange = {
                .aspectMask = aspect,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1
            }
        };

        VkDependencyInfo dependecyinfo {
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier
        };

        vkCmdPipelineBarrier2(cmdbuf, &dependecyinfo);
    }

    void Renderer::transitionImage(VkCommandBuffer cmdbuf, Image& image,
                                   VkImageAspectFlags aspect,
                                   VkImageLayout oldlayout, VkImageLayout newlayout,
                                   VkPipelineStageFlags2 stagesrc, VkPipelineStageFlags2 stagedst,
                                   VkAccessFlags2 accesssrc, VkAccessFlags2 accessdst)
    {
        VkImageMemoryBarrier2 barrier {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
            .srcStageMask = stagesrc,
            .srcAccessMask = accesssrc,
            .dstStageMask = stagedst,
            .dstAccessMask = accessdst,
            .oldLayout = oldlayout,
            .newLayout = newlayout,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image.m_handle,
            .subresourceRange = fullrange(image)
        };

        VkDependencyInfo dependecyinfo {
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier
        };

        vkCmdPipelineBarrier2(cmdbuf, &dependecyinfo);
    }


    void Renderer::recordCommands(VkCommandBuffer cmdbuf, const RenderData& renderdata, RenderStats& stats)
    {
        m_gputimer.reset(cmdbuf, m_frameindex);
        m_gputimer.begin(cmdbuf, m_frameindex, Scope::Frame);
        transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        transitionImage(cmdbuf, m_depthimage.m_handle,
                VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

        m_gputimer.begin(cmdbuf, m_frameindex, Scope::Scene);
        beginSwapchainRendering(cmdbuf);

        const u32 cubecount = static_cast<u32>(renderdata.cubes.size());
        if (cubecount > 0 && m_cubepipeline) {
            m_cubepipeline->bind(cmdbuf);
            const std::array cubesets {
                m_camerasets[m_frameindex],
                m_meshinstancesets[m_frameindex],
                m_textureset
            };
            vkCmdBindDescriptorSets(cmdbuf,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    m_cubepipeline->layout(),
                    0, static_cast<u32>(cubesets.size()),
                    cubesets.data(),
                    0,
                    nullptr);
            const VkBuffer vertexbuffer = m_cubevertexbuffer.m_handle;
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &vertexbuffer, &offset);
            vkCmdBindIndexBuffer(cmdbuf, m_cubeindexbuffer.m_handle, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmdbuf, m_cubeindexcount, cubecount, 0, 0, 0);
            stats.instances = cubecount;
            ++stats.drawcalls;
        }

        if (m_debugvertexcount > 0 && m_debugpipeline) {
            m_debugpipeline->bind(cmdbuf);
            vkCmdBindDescriptorSets(cmdbuf,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    m_debugpipeline->layout(),
                    0, 1,
                    &m_camerasets[m_frameindex],
                    0,
                    nullptr);
            const VkBuffer debugbuffer = m_framedata[m_frameindex].debugvertexbuffer.m_handle;
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &debugbuffer, &offset);
            vkCmdDraw(cmdbuf, m_debugvertexcount, 1, 0, 0);
            ++stats.drawcalls;
        }
        endSwapchainRendering(cmdbuf);
        m_gputimer.end(cmdbuf, m_frameindex, Scope::Scene);
        m_gputimer.begin(cmdbuf, m_frameindex, Scope::Ui);
        if (m_overlay) {
            transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            VkRenderingAttachmentInfo ui {
                .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                    .imageView = m_swapchain->uiviews()[m_imageindex],
                    .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                    .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            };
            VkRenderingInfoKHR renderinfo {
                .sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
                    .renderArea = {.offset = {0, 0}, .extent = m_swapchain->extent()},
                    .layerCount = 1,
                    .colorAttachmentCount = 1,
                    .pColorAttachments = &ui,
            };
            vkCmdBeginRendering(cmdbuf, &renderinfo);
            m_overlay->record(cmdbuf);
            vkCmdEndRendering(cmdbuf);
        }
        m_gputimer.end(cmdbuf, m_frameindex, Scope::Ui);

        transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_NONE,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_NONE);

        m_gputimer.end(cmdbuf, m_frameindex, Scope::Frame);
    }

    void Renderer::prepareFrame(VkCommandBuffer cmdbuf, const RenderData& renderdata)
    {
        if (renderdata.cubes.size() > MAXMESHINSTANCES) {
            throw std::runtime_error("Too many cube instances");
        }
        if (!renderdata.cubes.empty()) {
            std::span<GpuMeshInstance> meshinstancespan = 
                mappedSpan<GpuMeshInstance>(m_framedata[m_frameindex].meshinstancebuffer, renderdata.cubes.size());
            for (size_t i = 0; i < renderdata.cubes.size(); ++i) {
                const MeshInstance& cube = renderdata.cubes[i];
                meshinstancespan[i] = GpuMeshInstance{
                    .model = cube.model,
                    .normalmatrix = glm::transpose(glm::inverse(cube.model)),
                    .color = cube.color,
                    .params = {cube.emissive, 0.0f, 0.0f, 0.0f},
                    .indices = cube.indices
                };
            }
        }

        m_debugvertexcount = static_cast<u32>(std::min<size_t>(renderdata.debuglines.size(), MAXDEBUGVERTICES));
        m_debugvertexcount -= m_debugvertexcount % 2;
        if (m_debugvertexcount > 0) {
            write(m_framedata[m_frameindex].debugvertexbuffer, std::span(renderdata.debuglines).first(m_debugvertexcount));
            // m_framedata[m_frameindex].debugvertexbuffer.write(std::span(renderdata.debuglines).first(m_debugvertexcount));
        }

        const CameraData& camera = renderdata.cameradata;
        CameraUBO ubo{};
        const VkExtent2D extent = m_swapchain->extent();
        const f32 aspect = extent.height > 0
            ? static_cast<f32>(extent.width) / static_cast<f32>(extent.height)
            : 1.0f;
        ubo.view = Math::perspectiveView(camera);
        ubo.proj = Math::perspectiveProjection(camera.fov, aspect, camera.znear, camera.zfar);
        const glm::vec3 eye = Math::orbitPosition(camera.target, camera.distance, camera.pitch, camera.yaw);
        ubo.position = glm::vec4(eye, 1.0f);
        ubo.viewproj = ubo.proj * ubo.view;
        ubo.invviewproj = glm::inverse(ubo.viewproj);
        write(m_framedata[m_frameindex].camerabuffer, std::span(&ubo, 1));
        // m_framedata[m_frameindex].camerabuffer.write(std::span(&ubo, 1));
    }

    VkCommandBuffer Renderer::currentCommandBuffer() const
    {
        if (!m_framestarted) {
            throw std::runtime_error("No frame currently active");
        }
        return m_framedata[m_frameindex].cmdbuf;
    }

    VkCommandBuffer Renderer::beginSingleTimeCommands()
    {
        VkCommandBufferAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = m_commandpool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1
        };
        VkCommandBuffer cmdbuffer;
        VkCheck(vkAllocateCommandBuffers(m_device->device(), &allocinfo, &cmdbuffer));

        VkCommandBufferBeginInfo begininfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        VkCheck(vkBeginCommandBuffer(cmdbuffer, &begininfo));

        return cmdbuffer;
    }

    void Renderer::endSingleTimeCommands(VkCommandBuffer cmdbuf)
    {
        vkEndCommandBuffer(cmdbuf);
        VkSubmitInfo submitinfo {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = 1,
            .pCommandBuffers = &cmdbuf
        };

        VkCheck(vkQueueSubmit(m_device->graphicsQueue(), 1, &submitinfo, VK_NULL_HANDLE));
        VkCheck(vkQueueWaitIdle(m_device->graphicsQueue()));

        vkFreeCommandBuffers(m_device->device(), m_commandpool, 1, &cmdbuf);
    }

    
    bool Renderer::createCommandPools() 
    {
        auto indices = m_device->findQueueFamilies(m_device->pdevice());
        VkCommandPoolCreateInfo poolinfo{};
        poolinfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolinfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolinfo.queueFamilyIndex = indices.graphicsFamily.value();
        if (!VkCheck(vkCreateCommandPool(m_device->device(), &poolinfo, nullptr, &m_commandpool))) {
            return false;
        }
        return true;
    }

    void Renderer::createCommandBuffers() 
    {
        m_framedata.resize(m_config.framesinflight);

        for (auto& data : m_framedata) {
            VkCommandBufferAllocateInfo allocinfo{};
            allocinfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocinfo.commandPool = m_commandpool;
            allocinfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocinfo.commandBufferCount = 1;
            VkCheck(vkAllocateCommandBuffers(m_device->device(), &allocinfo, &data.cmdbuf));
        }
    }

    bool Renderer::createSyncObjects()
    {
        VkSemaphoreCreateInfo semaphoreinfo{};
        semaphoreinfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceinfo{};
        fenceinfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceinfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (auto& data : m_framedata) {
            auto semaphore = createUnique<vkDestroySemaphore>(m_device->device(), vkCreateSemaphore, semaphoreinfo);
            if (!VkCheck(vkCreateSemaphore(m_device->device(), &semaphoreinfo, nullptr, &data.imageavailablesemaphore))) {
                return false;
            }
            auto fence = createUnique<vkDestroyFence>(m_device->device(), vkCreateFence, fenceinfo);
            if (!VkCheck(vkCreateFence(m_device->device(), &fenceinfo, nullptr, &data.inflightfence))) {
                return false;
            }
        }
        return true;
    }

    //log if fails???
    bool Renderer::createCameraBuffers()
    {
        const VkDeviceSize buffersize = sizeof(CameraUBO);
        for (auto& data : m_framedata) {
            bool success = createBuffer(*m_device,
                    data.camerabuffer,
                    buffersize,
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            // auto buf = Buffer::create(*m_device,
            //         buffersize,
            //         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            //         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!success) {
                return false;
            }
            success = createBuffer(*m_device,
                    data.meshinstancebuffer,
                    sizeof(GpuMeshInstance) * MAXMESHINSTANCES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            // buf = Buffer::create(*m_device,
            //         sizeof(GpuMeshInstance) * MAXMESHINSTANCES,
            //         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            //         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!success) {
                return false;
            }


            success = createBuffer(*m_device,
                    data.debugvertexbuffer,
                    sizeof(DebugVertex) * MAXDEBUGVERTICES,
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            // buf = Buffer::create(*m_device,
            //         sizeof(DebugVertex) * MAXDEBUGVERTICES,
            //         VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            //         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!success) {
                return false;
            }
        }
        return true;
    }

    bool Renderer::createCameraSetLayout()
    {
        VkDescriptorSetLayoutBinding binding{
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
            .pImmutableSamplers = nullptr
        };
        VkDescriptorSetLayoutCreateInfo info{
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = 1,
            .pBindings = &binding
        };

        auto cameralayout = createUnique<vkDestroyDescriptorSetLayout>(m_device->device(), vkCreateDescriptorSetLayout, info);
        if (!VkCheck(vkCreateDescriptorSetLayout(m_device->device(), &info, nullptr, &m_camerasetlayout))) {
            return false;
        }

        VkDescriptorSetLayoutBinding storagebinding {
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
            .pImmutableSamplers = nullptr
        };
        VkDescriptorSetLayoutCreateInfo storageinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = 1,
            .pBindings = &storagebinding
        };
        if (!VkCheck(vkCreateDescriptorSetLayout(m_device->device(), &storageinfo, nullptr, &m_meshinstancesetlayout))) {
            return false;
        }

        const std::array<VkDescriptorSetLayoutBinding, 2> bindingss {{
            { .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
              .descriptorCount = MAXBINDLESSSAMPLERS, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT },
            { .binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
              .descriptorCount = MAXBINDLESSTEXTURES, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT },
        }};
        constexpr VkDescriptorBindingFlags bindlessflags =
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
        const std::array<VkDescriptorBindingFlags, 2> bindingflags { bindlessflags, bindlessflags };

        VkDescriptorSetLayoutBindingFlagsCreateInfo flagsinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
            .bindingCount = static_cast<u32>(bindingflags.size()),
            .pBindingFlags = bindingflags.data()
        };
        VkDescriptorSetLayoutCreateInfo texturesamplerinfoo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = &flagsinfo,
            .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
            .bindingCount = static_cast<u32>(bindingss.size()),
            .pBindings = bindingss.data()
        };
        if (!VkCheck(vkCreateDescriptorSetLayout(m_device->device(), &texturesamplerinfoo, nullptr, &m_texturelayout))) {
            return false;
        }

        return true;
    }

    void Renderer::updateCameraSets()
    {
        for (size_t i = 0; i < m_framedata.size(); ++i) {
            VkDescriptorBufferInfo bufinfo {
                .buffer = m_framedata[i].camerabuffer.m_handle,
                .offset = 0,
                .range = sizeof(CameraUBO)
            };
            VkWriteDescriptorSet write{
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = m_camerasets[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .pBufferInfo = &bufinfo
            };
            vkUpdateDescriptorSets(m_device->device(), 1, &write, 0, nullptr);

            VkDescriptorBufferInfo meshinfo {
                .buffer = m_framedata[i].meshinstancebuffer.m_handle,
                .offset = 0,
                .range = VK_WHOLE_SIZE
            };
            VkWriteDescriptorSet meshwrite {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = m_meshinstancesets[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .pBufferInfo = &meshinfo
            };
            vkUpdateDescriptorSets(m_device->device(), 1, &meshwrite, 0, nullptr);
        }
    }

    void Renderer::recreateSwapchain()
    {
        i32 width;
        i32 height;
        glm::ivec2 size = framebufferSize(m_window);
        while (size.x <= 0 || size.y <= 0) {
            if (shouldWindowClose(m_window)) {
                return;
            }
            waitWindowEvents();
            size = framebufferSize(m_window);
        }

        VkCheck(vkDeviceWaitIdle(m_device->device()));
        auto replacement = std::make_unique<SwapChain>(*m_device, m_window, m_config, m_swapchain->swapchain());
        m_swapchain = std::move(replacement);
        destroyImage(*m_device, m_depthimage);
        bool success = createImage(*m_device, m_depthimage, {
                .width = m_swapchain->extent().width,
                .height = m_swapchain->extent().height,
                .format = m_depthformat,
                .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL
                });
        if (!success) {
            LS_LOG_ERROR(m_consolelogger, "failed to create depth image");
            m_initialized = false;
            return;
        }

        m_framebufferresized = false;
    }

    bool Renderer::createDescriptorPool()
    {
        std::array<VkDescriptorPoolSize, 2> poolsizes{};
        poolsizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolsizes[0].descriptorCount = static_cast<u32>(m_framedata.size());
        poolsizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolsizes[1].descriptorCount = static_cast<u32>(m_framedata.size());

        VkDescriptorPoolCreateInfo poolinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = static_cast<u32>(m_framedata.size() * 2),
            .poolSizeCount = static_cast<u32>(poolsizes.size()),
            .pPoolSizes = poolsizes.data()
        };

        if (!VkCheck(vkCreateDescriptorPool(m_device->device(), &poolinfo, nullptr, &m_descriptorpool))) {
            return false;
        }

        const std::array<VkDescriptorPoolSize, 2> bindlesspool {{
            { VK_DESCRIPTOR_TYPE_SAMPLER, MAXBINDLESSSAMPLERS },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAXBINDLESSTEXTURES },
        }};
        VkDescriptorPoolCreateInfo bindlesspoolinfo {
             .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
             .flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
             .maxSets = 1,
             .poolSizeCount = static_cast<u32>(bindlesspool.size()),
             .pPoolSizes = bindlesspool.data()
        };
        if (!VkCheck(vkCreateDescriptorPool(m_device->device(), &bindlesspoolinfo, nullptr, &m_bindlesspool))) {
            return false;
        }
        return true;
    }

    bool Renderer::allocateCameraDescriptors()
    {
        std::vector<VkDescriptorSetLayout> layouts(m_framedata.size(), m_camerasetlayout);
        m_camerasets.resize(m_framedata.size());
        VkDescriptorSetAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptorpool,
            .descriptorSetCount = static_cast<u32>(m_camerasets.size()),
            .pSetLayouts = layouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &allocinfo, m_camerasets.data()))) {
            return false;
        }

        std::vector<VkDescriptorSetLayout> meshlayouts(m_framedata.size(), m_meshinstancesetlayout);
        m_meshinstancesets.resize(m_framedata.size());
        VkDescriptorSetAllocateInfo meshallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptorpool,
            .descriptorSetCount = static_cast<u32>(m_meshinstancesets.size()),
            .pSetLayouts = meshlayouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &meshallocinfo, m_meshinstancesets.data()))) {
            return false;
        }

        VkDescriptorSetAllocateInfo textureallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_bindlesspool,
            .descriptorSetCount = 1,
            .pSetLayouts = &m_texturelayout
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &textureallocinfo, &m_textureset))) {
            return false;
        }
        return true;
    }

    bool Renderer::createDeviceLocalBuffer(Buffer& buffer, const void* data, VkDeviceSize size, VkBufferUsageFlags usage)
    {
        // staging buffer (host visible) -> device local buffer
        Buffer staging;
        if (!createStagingBuffer(staging, size, const_cast<void*>(data))) {
            return false;
        }

        if (!createBuffer(*m_device,
                    buffer,
                    size,
                    usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            return false;
        }
        copyBuffer(staging, buffer, size);
        destroyBuffer(*m_device, staging);
        return true;
    }

    void Renderer::copyBuffer(Buffer& src, Buffer& dst, VkDeviceSize size)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        const VkBufferCopy region {
            .srcOffset = 0,
            .dstOffset = 0,
            .size = size
        };
        vkCmdCopyBuffer(cmdbuf, src.m_handle, dst.m_handle, 1, &region);
        endSingleTimeCommands(cmdbuf); // waits for the queue, so the staging buffer can be freed after
    }

    void Renderer::applyPendingVsync()
    {
        if (!m_pendingvsync) {
            return;
        }
        m_config.vsync = *m_pendingvsync;
        m_pendingvsync.reset();
        recreateSwapchain();
    }

    void Renderer::createCubeMesh()
    {
        const MeshData cube = Primitives::cube();
        bool success = createDeviceLocalBuffer(m_cubevertexbuffer, cube.vertices.data(),
                cube.vertices.size() * sizeof(Vertex),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

        if (!success) {
            LS_LOG_ERROR(m_consolelogger, "failed to create cubevertexbuffer");
            return;
        }
        success = createDeviceLocalBuffer(m_cubeindexbuffer, cube.indices.data(),
                cube.indices.size() * sizeof(u32),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (!success) {
            LS_LOG_ERROR(m_consolelogger, "failed to create cubeindexbuffer");
            return;
        }
        m_cubeindexcount = static_cast<u32>(cube.indices.size());
    }

    void Renderer::createCubePipeline()
    {
        auto shader = readShaderFile(shaderPath("cube.spv"));
        if (!shader) {
            LS_LOG_ERROR(m_consolelogger, shader.error());
            return;
        }
        const std::array layouts {
            m_camerasetlayout,
            m_meshinstancesetlayout, // set 1: one storage buffer with the instances
            m_texturelayout
        };
        const std::array bindings {
            Vertex::bindingDescription(0, VK_VERTEX_INPUT_RATE_VERTEX)
        };
        const auto attributes = Vertex::attributeDescription();

        auto pipeline = PipelineBuilder{}
        .shader(*shader)
        .vertexInput(bindings, attributes)
        .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
        .cullMode(VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE)
        .depth(true, true, VK_COMPARE_OP_LESS)
        .deptBias(false)
        .alphablend(false)
        .colorFormats({m_swapchain->imageformat()})
        .depthFormat(m_depthformat)
        .descriptorSetLayouts(layouts)
        .build(*m_device);
        if (!pipeline) {
            LS_LOG_VK_ERROR(m_consolelogger, pipeline.error());
            return;
        }
        m_cubepipeline = std::move(pipeline.value());
    }

    void Renderer::createDebugPipeline()
    {
        auto shader = readShaderFile(shaderPath("debug.spv"));
        if (!shader) {
            LS_LOG_ERROR(m_consolelogger, shader.error());
            return;
        }
        const std::array layouts {
            m_camerasetlayout
        };
        const std::array bindings {
            VkVertexInputBindingDescription {
                .binding = 0,
                .stride = sizeof(DebugVertex),
                .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
            }
        };
        const std::array attributes {
            VkVertexInputAttributeDescription {
                .location = 0,
                .binding = 0,
                .format = VK_FORMAT_R32G32B32_SFLOAT,
                .offset = offsetof(DebugVertex, position)
            },
            VkVertexInputAttributeDescription {
                .location = 1,
                .binding = 0,
                .format = VK_FORMAT_R32G32B32_SFLOAT,
                .offset = offsetof(DebugVertex, color)
            }
        };

        auto pipeline = PipelineBuilder{}
        .shader(*shader)
        .vertexInput(bindings, attributes)
        .topology(VK_PRIMITIVE_TOPOLOGY_LINE_LIST)
        .cullMode(VK_CULL_MODE_NONE)
        .depth(true, false, VK_COMPARE_OP_LESS_OR_EQUAL)
        .deptBias(false)
        .alphablend(false)
        .colorFormats({m_swapchain->imageformat()})
        .depthFormat(m_depthformat)
        .descriptorSetLayouts(layouts)
        .build(*m_device);
        if (!pipeline) {
            LS_LOG_VK_ERROR(m_consolelogger, pipeline.error());
            return;
        }
        m_debugpipeline = std::move(pipeline.value());
    }

} // namespace Lumos
