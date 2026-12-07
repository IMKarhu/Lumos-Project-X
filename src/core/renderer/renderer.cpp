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
        auto image = Image::create(*m_device, {
                .width = m_swapchain->extent().width,
                .height = m_swapchain->extent().height,
                .format = m_depthformat,
                .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL
                });
        if (!image) {
            LS_LOG_VK_ERROR(m_consolelogger, image.error());
            m_initialized = false;
            return;
        }
        m_depthimage = std::move(*image);

        if (!VkCheck(createCommandPools())) {
            m_initialized = false;
            return;
        }

        /*
         * these can fail as well.
         * come up with a something to handle it
         */
        createCommandBuffers();
        if (!VkCheck(createSyncObjects())) {
            m_initialized = false;
            return;
        }

        /*
         * no error check in buffer creation yet
         * will need to make them as some point
         */
        if (!VkCheck(createCameraBuffers())) {
            m_initialized = false;
            return;
        }

        if (!VkCheck(createCameraSetLayout())) {
            m_initialized = false;
            return;
        }

        if (!VkCheck(createDescriptorPool())) {
            m_initialized = false;
            return;
        }

        if (!allocateCameraDescriptors()) {
            m_initialized = false;
            return;
        }

        updateCameraSets();
        const std::array descriptorlayouts {
            m_camerasetlayout.handle(),
            m_entitysetlayout.handle(),
            m_texturelayout.handle()
        };
        auto buffer = readShaderFile(shaderPath("sprite.spv"));
        if (!buffer) {
            LS_LOG_ERROR(m_consolelogger, buffer.error());
            m_initialized = false;
            return;
        }
        auto defaultp = PipelineBuilder{}
        .shader(*buffer)
        .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
        .descriptorSetLayouts(descriptorlayouts)
        .depthFormat(m_depthformat)
        .deptBias(false)
        .alphablend()
        .depth(true, false)
        .cullMode(VK_CULL_MODE_NONE)
        .colorFormats({m_swapchain->imageformat()})
        .build(*m_device);
        if (!defaultp) {
            ConsoleLogger logger;
            LS_LOG_VK_ERROR(logger, defaultp.error());
            m_initialized = false;
            return;
        } else {
            m_defaultpipeline = std::move(defaultp.value());
        }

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
    }

    uint32_t Renderer::registerTexture(const Image& image)
    {
        const uint32_t index = m_nexttextureidx++;
        VkDescriptorImageInfo info {
            .imageView = image.imageview(),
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

    uint32_t Renderer::registerSampler(VkSampler sampler)
    {
        if (auto it = std::ranges::find(m_bindlesssamplers, sampler);
                it != m_bindlesssamplers.end()) {
            return static_cast<uint32_t>(it - m_bindlesssamplers.begin());
        }
        const uint32_t index = static_cast<uint32_t>(m_bindlesssamplers.size());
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
            .imagecount = static_cast<uint32_t>(m_swapchain->images().size()),
            .colorformat = m_swapchain->imageformat(),
            .uiformat = m_swapchain->uiformat(),
            .depthformat = m_depthformat
        };
    }

    void Renderer::setOverlay(Overlay* overlay)
    {
        m_overlay = overlay;
    }

    std::expected<Image, VkResult> Renderer::createImage(const ImageDescription& desc)
    {
        auto image = Image::create(*m_device, desc);
        if (!image) {
            return std::unexpected(image.error());
        }
        return image;
    }

    std::expected<Buffer, VkResult> Renderer::createStagingBuffer(VkDeviceSize bufsize, void* data)
    {
        auto buf = Buffer::create(*m_device, bufsize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (!buf) {
            return std::unexpected(buf.error());
        }
        buf->write(std::span(static_cast<const std::byte*>(data), bufsize));
        return buf;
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
            .image = image.image(),
            .subresourceRange = image.fullrange()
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


    void Renderer::copyBufferToImage(const Buffer& buffer, const Image& image, uint32_t levelcount, std::span<const VkDeviceSize> leveloffsets)
    {
        const ImageDescription& desc = image.description();
        assert(levelcount <= desc.miplevels);
        assert(leveloffsets.size() == levelcount);

        std::vector<VkBufferImageCopy> regions;
        regions.reserve(levelcount);
        for (uint32_t i = 0; i < levelcount; ++i) {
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
                               buffer.buffer(),
                               image.image(),
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<uint32_t>(regions.size()),
                               regions.data());
        endSingleTimeCommands(cmdbuf);
    }

    void Renderer::render(const RenderData& renderdata)
    {
        if (!beginFrame()) {
            return;
        }
        prepareFrame(currentCommandBuffer(), renderdata);
        recordCommands(currentCommandBuffer(), renderdata);
        endFrame();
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

    bool Renderer::beginFrame()
    {
        auto& frame = m_framedata[m_frameindex];
        VkCheck(vkWaitForFences(m_device->device(), 1, frame.inflightfence.handlePtr(), VK_TRUE, UINT64_MAX));
        VkResult result = vkAcquireNextImageKHR(m_device->device(),
                                                m_swapchain->swapchain(),
                                                UINT64_MAX,
                                                frame.imageavailablesemaphore.handle(),
                                                VK_NULL_HANDLE,
                                                &m_imageindex);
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

    void Renderer::endFrame()
    {
        auto& frame = m_framedata[m_frameindex];
        VkCheck(vkEndCommandBuffer(frame.cmdbuf));

        VkSubmitInfo submitinfo{};
        submitinfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

        VkSemaphore waitSemaphores[] = { frame.imageavailablesemaphore.handle() };
        VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
        submitinfo.waitSemaphoreCount = 1;
        submitinfo.pWaitSemaphores = waitSemaphores;
        submitinfo.pWaitDstStageMask = waitStages;
        submitinfo.commandBufferCount = 1;
        submitinfo.pCommandBuffers = &frame.cmdbuf;
        VkSemaphore signalSemaphores[] = { m_swapchain->renderfinishedsemaphores()[m_imageindex].handle() };
        submitinfo.signalSemaphoreCount = 1;
        submitinfo.pSignalSemaphores = signalSemaphores;

        VkCheck(vkResetFences(m_device->device(), 1, frame.inflightfence.handlePtr()));

        VkCheck(vkQueueSubmit(m_device->graphicsQueue(), 1, &submitinfo, frame.inflightfence.handle()));

        VkPresentInfoKHR presentinfo{};
        presentinfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentinfo.waitSemaphoreCount = 1;
        presentinfo.pWaitSemaphores = signalSemaphores;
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
            .imageView = m_depthimage.imageview(),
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

        uint32_t width = static_cast<float>(m_swapchain->extent().width);
        uint32_t height = static_cast<float>(m_swapchain->extent().height);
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
            .image = image.image(),
            .subresourceRange = image.fullrange()
        };

        VkDependencyInfo dependecyinfo {
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier
        };

        vkCmdPipelineBarrier2(cmdbuf, &dependecyinfo);
    }


    void Renderer::recordCommands(VkCommandBuffer cmdbuf, const RenderData& renderdata)
    {
        transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        transitionImage(cmdbuf, m_depthimage.image(),
                VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        beginSwapchainRendering(cmdbuf);

        const uint32_t cubecount = static_cast<uint32_t>(renderdata.cubes.size());
        if (cubecount > 0 && m_cubepipeline) {
            m_cubepipeline->bind(cmdbuf);
            const std::array cubesets {
                m_camerasets[m_frameindex],
                m_meshinstancesets[m_frameindex]
            };
            vkCmdBindDescriptorSets(cmdbuf,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    m_cubepipeline->layout(),
                    0, static_cast<uint32_t>(cubesets.size()),
                    cubesets.data(),
                    0,
                    nullptr);
            const VkBuffer vertexbuffer = m_cubevertexbuffer.buffer();
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &vertexbuffer, &offset);
            vkCmdBindIndexBuffer(cmdbuf, m_cubeindexbuffer.buffer(), 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmdbuf, m_cubeindexcount, cubecount, 0, 0, 0);
        }

        m_defaultpipeline->bind(cmdbuf);
        vkCmdBindDescriptorSets(cmdbuf,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                m_defaultpipeline->layout(),
                0, 1,
                &m_camerasets[m_frameindex],
                0,
                nullptr);
        vkCmdBindDescriptorSets(cmdbuf,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                m_defaultpipeline->layout(),
                1, 1,
                &m_entityset[m_frameindex],
                0,
                nullptr);
        vkCmdBindDescriptorSets(cmdbuf,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                m_defaultpipeline->layout(),
                2, 1,
                &m_textureset,
                0,
                nullptr);

        const uint32_t count = renderdata.renderobjects.size();
        if (count > 0) {
            vkCmdDraw(cmdbuf, 6, count, 0, 0);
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
            const VkBuffer debugbuffer = m_framedata[m_frameindex].debugvertexbuffer.buffer();
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &debugbuffer, &offset);
            vkCmdDraw(cmdbuf, m_debugvertexcount, 1, 0, 0);
        }
        endSwapchainRendering(cmdbuf);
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
        transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_NONE,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_NONE);
    }

    void Renderer::prepareFrame(VkCommandBuffer cmdbuf, const RenderData& renderdata)
    {
        std::vector<GpuEntity> m_entities;
        m_entities.reserve(renderdata.renderobjects.size());
        for (const auto& object : renderdata.renderobjects) {
            GpuEntity ent {
                .positionAndsize = {
                    object.position.x,
                    object.position.y,
                    object.size.x,
                    object.size.y
                }
            };
            ent.rotationdata.x = object.rotation;
            ent.color = object.color;
            ent.uvrect = object.uvrect;
            ent.indices = {object.textureindex, object.samplerindex, 0, 0};
            m_entities.push_back(ent);
        }
        if (m_entities.size() > MAXENTITIES) {
            throw std::runtime_error("Too many render entities. should probably separate them more");
        }

        if (!m_entities.empty()) {
            m_framedata[m_frameindex].entitybuffer.write(m_entities);
        }

        if (renderdata.cubes.size() > MAXMESHINSTANCES) {
            throw std::runtime_error("Too many cube instances");
        }
        if (!renderdata.cubes.empty()) {
            std::vector<GpuMeshInstance> instances;
            instances.reserve(renderdata.cubes.size());
            for (const auto& cube : renderdata.cubes) {
                instances.push_back({
                    .model = cube.model,
                    .normalmatrix = glm::transpose(glm::inverse(cube.model)),
                    .color = cube.color,
                    .params = {cube.emissive, 0.0f, 0.0f, 0.0f}
                });
            }
            m_framedata[m_frameindex].meshinstancebuffer.write(instances);
        }

        m_debugvertexcount = static_cast<uint32_t>(std::min<size_t>(renderdata.debuglines.size(), MAXDEBUGVERTICES));
        m_debugvertexcount -= m_debugvertexcount % 2;
        if (m_debugvertexcount > 0) {
            m_framedata[m_frameindex].debugvertexbuffer.write(std::span(renderdata.debuglines).first(m_debugvertexcount));
        }

        const CameraData& camera = renderdata.cameradata;
        CameraUBO ubo{};
        if (camera.cameratype == CameraType::Perspective) {
            const VkExtent2D extent = m_swapchain->extent();
            const float aspect = extent.height > 0
                ? static_cast<float>(extent.width) / static_cast<float>(extent.height)
                : 1.0f;
            ubo.view = Math::perspectiveView(camera);
            ubo.proj = Math::perspectiveProjection(camera.fov, aspect, camera.znear, camera.zfar);
            const glm::vec3 eye = Math::orbitPosition(camera.target, camera.distance, camera.pitch, camera.yaw);
            ubo.position = glm::vec4(eye, 1.0f);
        } else {
            ubo.view = Math::view(camera.rotation, camera.position);
            ubo.proj = Math::orthoProjection(camera.size, camera.zoom);
            ubo.position = glm::vec4(camera.position, 1.0f);
        }
        ubo.viewproj = ubo.proj * ubo.view;
        ubo.invviewproj = glm::inverse(ubo.viewproj);
        m_framedata[m_frameindex].camerabuffer.write(std::span(&ubo, 1));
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
            .commandPool = m_commandpool.handle(),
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

        vkFreeCommandBuffers(m_device->device(), m_commandpool.handle(), 1, &cmdbuf);
    }

    
    VkResult Renderer::createCommandPools() 
    {
        auto indices = m_device->findQueueFamilies(m_device->pdevice());
        VkCommandPoolCreateInfo poolinfo{};
        poolinfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolinfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolinfo.queueFamilyIndex = indices.graphicsFamily.value();
        auto pool = createUnique<vkDestroyCommandPool>(m_device->device(), vkCreateCommandPool, poolinfo);
        if (!pool) {
            return pool.error();
        }
        m_commandpool = std::move(*pool);
        return VK_SUCCESS;
    }

    void Renderer::createCommandBuffers() 
    {
        m_framedata.resize(m_config.framesinflight);

        for (auto& data : m_framedata) {
            VkCommandBufferAllocateInfo allocinfo{};
            allocinfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocinfo.commandPool = m_commandpool.handle();
            allocinfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocinfo.commandBufferCount = 1;
            VkCheck(vkAllocateCommandBuffers(m_device->device(), &allocinfo, &data.cmdbuf));
        }
    }

    VkResult Renderer::createSyncObjects()
    {
        VkSemaphoreCreateInfo semaphoreinfo{};
        semaphoreinfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceinfo{};
        fenceinfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceinfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (auto& data : m_framedata) {
            auto semaphore = createUnique<vkDestroySemaphore>(m_device->device(), vkCreateSemaphore, semaphoreinfo);
            if (!semaphore) {
                return semaphore.error();
            }
            data.imageavailablesemaphore = std::move(*semaphore);

            auto fence = createUnique<vkDestroyFence>(m_device->device(), vkCreateFence, fenceinfo);
            if (!fence) {
                return fence.error();
            }
            data.inflightfence = std::move(*fence);
        }
        return VK_SUCCESS;
    }

    VkResult Renderer::createCameraBuffers()
    {
        const VkDeviceSize buffersize = sizeof(CameraUBO);
        for (auto& data : m_framedata) {
            auto buf = Buffer::create(*m_device,
                    buffersize,
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!buf) {
                return buf.error();
            }
            data.camerabuffer = std::move(*buf);
            buf = Buffer::create(*m_device,
                    sizeof(GpuEntity) * MAXENTITIES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!buf) {
                return buf.error();
            }

            data.entitybuffer = std::move(*buf);

            buf = Buffer::create(*m_device,
                    sizeof(GpuMeshInstance) * MAXMESHINSTANCES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!buf) {
                return buf.error();
            }

            data.meshinstancebuffer = std::move(*buf);

            buf = Buffer::create(*m_device,
                    sizeof(DebugVertex) * MAXDEBUGVERTICES,
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!buf) {
                return buf.error();
            }

            data.debugvertexbuffer = std::move(*buf);
        }
        return VK_SUCCESS;
    }

    VkResult Renderer::createCameraSetLayout()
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
        if (!cameralayout) {
            return cameralayout.error();
        }
        m_camerasetlayout = std::move(*cameralayout);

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
        auto entlayout = createUnique<vkDestroyDescriptorSetLayout>(m_device->device(), vkCreateDescriptorSetLayout, storageinfo);
        if (!entlayout) {
            return entlayout.error();
        }
        m_entitysetlayout = std::move(*entlayout);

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
            .bindingCount = static_cast<uint32_t>(bindingflags.size()),
            .pBindingFlags = bindingflags.data()
        };
        VkDescriptorSetLayoutCreateInfo texturesamplerinfoo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = &flagsinfo,
            .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
            .bindingCount = static_cast<uint32_t>(bindingss.size()),
            .pBindings = bindingss.data()
        };
        auto texlayout = createUnique<vkDestroyDescriptorSetLayout>(m_device->device(), vkCreateDescriptorSetLayout, texturesamplerinfoo);
        if (!texlayout) {
            return texlayout.error();
        }
        m_texturelayout = std::move(*texlayout);
        return VK_SUCCESS;
    }

    void Renderer::updateCameraSets()
    {
        for (size_t i = 0; i < m_framedata.size(); ++i) {
            VkDescriptorBufferInfo bufinfo {
                .buffer = m_framedata[i].camerabuffer.buffer(),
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

            VkDescriptorBufferInfo storageinfo {
                .buffer = m_framedata[i].entitybuffer.buffer(),
                .offset = 0,
                .range = VK_WHOLE_SIZE
            };
            VkWriteDescriptorSet entitywrite {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = m_entityset[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .pBufferInfo = &storageinfo

            };
            vkUpdateDescriptorSets(m_device->device(), 1, &entitywrite, 0, nullptr);

            VkDescriptorBufferInfo meshinfo {
                .buffer = m_framedata[i].meshinstancebuffer.buffer(),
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
        int width;
        int height;
        m_window.windowDimensions(width, height);
        while (width <= 0 || height <= 0) {
            if (m_window.shouldClose()) {
                return;
            }
            m_window.waitEvents();
            m_window.windowDimensions(width, height);
        }

        VkCheck(vkDeviceWaitIdle(m_device->device()));
        auto replacement = std::make_unique<SwapChain>(*m_device, m_window, m_config, m_swapchain->swapchain());
        m_swapchain = std::move(replacement);
        auto image = Image::create(*m_device, {
                .width = m_swapchain->extent().width,
                .height = m_swapchain->extent().height,
                .format = m_depthformat,
                .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL
                });
        if (!image) {
            LS_LOG_VK_ERROR(m_consolelogger, image.error());
            m_initialized = false;
            return;
        }
        m_depthimage = std::move(*image);

        m_framebufferresized = false;
    }

    VkResult Renderer::createDescriptorPool()
    {
        std::array<VkDescriptorPoolSize, 2> poolsizes{};
        poolsizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolsizes[0].descriptorCount = static_cast<uint32_t>(m_framedata.size());
        poolsizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolsizes[1].descriptorCount = static_cast<uint32_t>(m_framedata.size() * 2);

        VkDescriptorPoolCreateInfo poolinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = static_cast<uint32_t>(m_framedata.size() * 3 + 1),
            .poolSizeCount = static_cast<uint32_t>(poolsizes.size()),
            .pPoolSizes = poolsizes.data()
        };

        auto pool = createUnique<vkDestroyDescriptorPool>(m_device->device(), vkCreateDescriptorPool, poolinfo);
        if (!pool) {
            return pool.error();
        }
        m_descriptorpool = std::move(*pool);

        const std::array<VkDescriptorPoolSize, 2> bindlesspool {{
            { VK_DESCRIPTOR_TYPE_SAMPLER, MAXBINDLESSSAMPLERS },
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MAXBINDLESSTEXTURES },
        }};
        VkDescriptorPoolCreateInfo bindlesspoolinfo {
             .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
             .flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
             .maxSets = 1,
             .poolSizeCount = static_cast<uint32_t>(bindlesspool.size()),
             .pPoolSizes = bindlesspool.data()
        };
        pool = createUnique<vkDestroyDescriptorPool>(m_device->device(), vkCreateDescriptorPool, bindlesspoolinfo);
        if (!pool) {
            return pool.error();
        }
        m_bindlesspool = std::move(*pool);
        return VK_SUCCESS;
    }

    bool Renderer::allocateCameraDescriptors()
    {
        std::vector<VkDescriptorSetLayout> layouts(m_framedata.size(), m_camerasetlayout.handle());
        m_camerasets.resize(m_framedata.size());
        VkDescriptorSetAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptorpool.handle(),
            .descriptorSetCount = static_cast<uint32_t>(m_camerasets.size()),
            .pSetLayouts = layouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &allocinfo, m_camerasets.data()))) {
            return false;
        }

        std::vector<VkDescriptorSetLayout> entitylayouts(m_framedata.size(), m_entitysetlayout.handle());
        m_entityset.resize(m_framedata.size());
        VkDescriptorSetAllocateInfo entityallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptorpool.handle(),
            .descriptorSetCount = static_cast<uint32_t>(m_entityset.size()),
            .pSetLayouts = entitylayouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &entityallocinfo, m_entityset.data()))) {
            return false;
        }

        m_meshinstancesets.resize(m_framedata.size());
        VkDescriptorSetAllocateInfo meshallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptorpool.handle(),
            .descriptorSetCount = static_cast<uint32_t>(m_meshinstancesets.size()),
            .pSetLayouts = entitylayouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &meshallocinfo, m_meshinstancesets.data()))) {
            return false;
        }

        VkDescriptorSetAllocateInfo textureallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_bindlesspool.handle(),
            .descriptorSetCount = 1,
            .pSetLayouts = m_texturelayout.handlePtr()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &textureallocinfo, &m_textureset))) {
            return false;
        }
        return true;
    }

    std::expected<Buffer, VkResult> Renderer::createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage)
    {
        // staging buffer (host visible) -> device local buffer
        auto staging = createStagingBuffer(size, const_cast<void*>(data));
        if (!staging) {
            return std::unexpected(staging.error());
        }
        auto buffer = Buffer::create(*m_device,
                size,
                usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!buffer) {
            return std::unexpected(buffer.error());
        }

        copyBuffer(staging.value(), buffer.value(), size);
        return buffer;
    }

    void Renderer::copyBuffer(Buffer& src, Buffer& dst, VkDeviceSize size)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        const VkBufferCopy region {
            .srcOffset = 0,
            .dstOffset = 0,
            .size = size
        };
        vkCmdCopyBuffer(cmdbuf, src.buffer(), dst.buffer(), 1, &region);
        endSingleTimeCommands(cmdbuf); // waits for the queue, so the staging buffer can be freed after
    }

    void Renderer::createCubeMesh()
    {
        const MeshData cube = Primitives::cube();
        auto buf = createDeviceLocalBuffer(cube.vertices.data(),
                cube.vertices.size() * sizeof(Vertex),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

        if (!buf) {
            LS_LOG_VK_ERROR(m_consolelogger, buf.error());
            return;
        }
        m_cubevertexbuffer = std::move(*buf);
        buf = createDeviceLocalBuffer(cube.indices.data(),
                cube.indices.size() * sizeof(uint32_t),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (!buf) {
            LS_LOG_VK_ERROR(m_consolelogger, buf.error());
            return;
        }
        m_cubeindexbuffer = std::move(*buf);
        m_cubeindexcount = static_cast<uint32_t>(cube.indices.size());
    }

    void Renderer::createCubePipeline()
    {
        auto shader = readShaderFile(shaderPath("cube.spv"));
        if (!shader) {
            LS_LOG_ERROR(m_consolelogger, shader.error());
            return;
        }
        const std::array layouts {
            m_camerasetlayout.handle(),
            m_entitysetlayout.handle() // set 1: one storage buffer with the instances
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
            m_camerasetlayout.handle()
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
