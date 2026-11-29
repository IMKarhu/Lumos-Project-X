#include "renderer.h"
#include <stdexcept>
#include <vector>
#include <cstring>
#include <array>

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
#include <algorithm>
#include <cstddef>
#include <glm/gtc/matrix_transform.hpp>

namespace Lumos
{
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
        m_depthformat = m_device->depthformat();
        m_depthimage = std::make_unique<Image>(*m_device,
                m_swapchain->extent().width, m_swapchain->extent().height,
                m_depthformat,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT);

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
        createCameraBuffers();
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
        auto buffer = readShaderFile("shaders/sprite.spv");
        if (!buffer) {
            LS_LOG_ERROR(m_consolelogger, "shaders/sprite.spv: buffer is null ");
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
        .colorFormats({VK_FORMAT_B8G8R8A8_SRGB})
        .build(*m_device);
        if (!defaultp) {
            ConsoleLogger logger;
            LS_LOG_VK_ERROR(logger, defaultp.error());
            m_initialized = false;
            return;
        } else {
            m_defaultpipeline = std::move(defaultp.value());
        }

        //grid
        const std::array gridlayouts {
            m_camerasetlayout.handle(),
        };
        auto gridbuffer = readShaderFile("shaders/grid2d.spv");
        if (!gridbuffer) {
            LS_LOG_ERROR(m_consolelogger, "shaders/grid2d.spv: buffer is null");
            m_initialized = false;
            return;
        }
        auto gridbuilder = PipelineBuilder{}
        .shader(*gridbuffer)
        .cullMode(VK_CULL_MODE_NONE)
        .depthFormat(m_depthformat)
        .depth(false, false)
        .alphablend()
        .colorFormats({VK_FORMAT_B8G8R8A8_SRGB})
        .descriptorSetLayouts(gridlayouts)
        .pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(GridPushConstant), 0)
        .build(*m_device);
        if (!gridbuilder) {
            LS_LOG_VK_ERROR(m_consolelogger, gridbuilder.error());
            m_initialized = false;
        } else {
            m_grid2dpipeline = std::move(gridbuilder.value());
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

    void Renderer::setTexture(const Image& image, const Sampler& sampler)
    {
        updateTextureDescriptor(image.imageview(), sampler.sampler());
    }

    std::unique_ptr<Image> Renderer::createImage(uint32_t width, uint32_t height)
    {
        //default constructed for now
        return std::make_unique<Image>(*m_device,
                width, height,
                VK_FORMAT_R8G8B8A8_SRGB,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT);
    }

    std::unique_ptr<Buffer> Renderer::createBuffer(VkDeviceSize bufsize, void* data)
    {
        std::unique_ptr<Buffer> buf = std::make_unique<Buffer>(*m_device, bufsize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* datas = buf->map();
        std::memcpy(datas, data, bufsize);
        buf->unmap();
        return std::move(buf);
    }

    std::unique_ptr<Sampler> Renderer::createSampler()
    {
        SamplerConfig config{
            .minfilter = FilterMode::Nearest,
            .magfilter = FilterMode::Nearest,
            .addressmodeu = AddressMode::ClampToEdge,
            .addressmodev = AddressMode::ClampToEdge,
            .addressmodew = AddressMode::ClampToEdge,
            .enableanisotropy = false
        };
        return std::make_unique<Sampler>(*m_device, config);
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

    void Renderer::copyBufferToImage(Buffer& buffer, VkImage image, uint32_t width, uint32_t height)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands();
        VkBufferImageCopy region {
            .bufferOffset = 0,
            .bufferRowLength = 0,
            .bufferImageHeight = 0,
            .imageSubresource {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel = 0,
                .baseArrayLayer = 0,
                .layerCount = 1
            },
            .imageOffset = {0, 0, 0},
            .imageExtent = {width, height, 1}
        };
        vkCmdCopyBufferToImage(cmdbuf,
                               buffer.buffer(),
                               image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               1,
                               &region);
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


    // bool Renderer::stenchilComponent(VkFormat format)
    // {
    //     return format == VK_FORMAT_D32_SFLOAT_S8_UINT || format == VK_FORMAT_D24_UNORM_S8_UINT;
    // }

    // VkSemaphore Renderer::createSemaphore()
    // {
    //     VkSemaphore semaphore;
    //     VkSemaphoreCreateInfo semaphoreinfo{};
    //     semaphoreinfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    //     VK_CHECK(vkCreateSemaphore(m_device, &semaphoreinfo, nullptr, &semaphore));
    //     return semaphore;
    // }

    /*********PRIVATE*********/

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
        VkSemaphore signalSemaphores[] = { m_renderfinishedsemaphore[m_imageindex].handle() };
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
            .imageView = m_depthimage->imageview(),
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

    void Renderer::recordCommands(VkCommandBuffer cmdbuf, const RenderData& renderdata)
    {
        transitionImage(cmdbuf, m_swapchain->images()[m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        transitionImage(cmdbuf, m_depthimage->image(),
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
            const VkBuffer vertexbuffer = m_cubevertexbuffer->buffer();
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &vertexbuffer, &offset);
            vkCmdBindIndexBuffer(cmdbuf, m_cubeindexbuffer->buffer(), 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmdbuf, m_cubeindexcount, cubecount, 0, 0, 0);
        }

        // m_grid2dpipeline->bind(cmdbuf);
        // vkCmdBindDescriptorSets(cmdbuf,
        //         VK_PIPELINE_BIND_POINT_GRAPHICS,
        //         m_grid2dpipeline->layout(),
        //         0, 1,
        //         &m_camerasets[m_frameindex],
        //         0,
        //         nullptr);
        // m_grid2dpipeline->pushconstants(cmdbuf, VK_SHADER_STAGE_FRAGMENT_BIT, m_gridpush);
        // vkCmdDraw(cmdbuf, 3, 1, 0, 0);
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
            const VkBuffer debugbuffer = m_framedata[m_frameindex].debugvertexbuffer->buffer();
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &debugbuffer, &offset);
            vkCmdDraw(cmdbuf, m_debugvertexcount, 1, 0, 0);
        }
        endSwapchainRendering(cmdbuf);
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
            m_entities.push_back(ent);
        }
        if (m_entities.size() > MAXENTITIES) {
            throw std::runtime_error("Too many render entities. should probably separate them more");
        }

        if (!m_entities.empty()) {
            const VkDeviceSize bytes = m_entities.size() * sizeof(GpuEntity);
            auto& buffer = *m_framedata[m_frameindex].entitybuffer;
            std::memcpy(buffer.map(), m_entities.data(), bytes);
            buffer.unmap();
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
            auto& meshbuffer = *m_framedata[m_frameindex].meshinstancebuffer;
            std::memcpy(meshbuffer.map(), instances.data(), instances.size() * sizeof(GpuMeshInstance));
            meshbuffer.unmap();
        }

        m_debugvertexcount = static_cast<uint32_t>(std::min<size_t>(renderdata.debuglines.size(), MAXDEBUGVERTICES));
        m_debugvertexcount -= m_debugvertexcount % 2;
        if (m_debugvertexcount > 0) {
            auto& debugbuffer = *m_framedata[m_frameindex].debugvertexbuffer;
            std::memcpy(debugbuffer.map(), renderdata.debuglines.data(), m_debugvertexcount * sizeof(DebugVertex));
            debugbuffer.unmap();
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
        auto& buffer = *m_framedata[m_frameindex].camerabuffer;
        std::memcpy(buffer.map(), &ubo, sizeof(CameraUBO));
        buffer.unmap();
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
            return std::unexpected(pool.error()).error();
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
                return std::unexpected(semaphore.error()).error();
            }
            data.imageavailablesemaphore = std::move(*semaphore);

            auto fence = createUnique<vkDestroyFence>(m_device->device(), vkCreateFence, fenceinfo);
            if (!fence) {
                return std::unexpected(semaphore.error()).error();
            }
            data.inflightfence = std::move(*fence);
        }
        m_renderfinishedsemaphore.resize(m_swapchain->images().size());
        for (size_t i = 0; i < m_renderfinishedsemaphore.size(); ++i) {
            auto semaphore = createUnique<vkDestroySemaphore>(m_device->device(), vkCreateSemaphore, semaphoreinfo);
            if (!semaphore) {
                return std::unexpected(semaphore.error()).error();
            }
            m_renderfinishedsemaphore[i] = std::move(*semaphore);
        }
        return VK_SUCCESS;
    }

    void Renderer::createCameraBuffers()
    {
        const VkDeviceSize buffersize = sizeof(CameraUBO);
        for (auto& data : m_framedata) {
            data.camerabuffer = std::make_unique<Buffer>(*m_device,
                    buffersize,
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            data.entitybuffer = std::make_unique<Buffer>(*m_device,
                    sizeof(GpuEntity) * MAXENTITIES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            data.meshinstancebuffer = std::make_unique<Buffer>(*m_device,
                    sizeof(GpuMeshInstance) * MAXMESHINSTANCES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            data.debugvertexbuffer = std::make_unique<Buffer>(*m_device,
                    sizeof(DebugVertex) * MAXDEBUGVERTICES,
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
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
            return std::unexpected(cameralayout.error()).error();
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
            return std::unexpected(cameralayout.error()).error();
        }
        m_entitysetlayout = std::move(*entlayout);

        VkDescriptorSetLayoutBinding texturebinding {
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
            .pImmutableSamplers = nullptr
        };
        VkDescriptorSetLayoutBinding samplerbinding {
            .binding = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
            .pImmutableSamplers = nullptr
        };
        const std::array<VkDescriptorSetLayoutBinding, 2> bindings {
            texturebinding,
            samplerbinding
        };

        VkDescriptorSetLayoutCreateInfo texturesamplerinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .bindingCount = static_cast<uint32_t>(bindings.size()),
            .pBindings = bindings.data()
        };
        auto texlayout = createUnique<vkDestroyDescriptorSetLayout>(m_device->device(), vkCreateDescriptorSetLayout, texturesamplerinfo);
        if (!texlayout) {
            return std::unexpected(cameralayout.error()).error();
        }
        m_texturelayout = std::move(*texlayout);
        return VK_SUCCESS;
    }

    void Renderer::updateCameraSets()
    {
        for (size_t i = 0; i < m_framedata.size(); ++i) {
            VkDescriptorBufferInfo bufinfo {
                .buffer = m_framedata[i].camerabuffer->buffer(),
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
                .buffer = m_framedata[i].entitybuffer->buffer(),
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
                .buffer = m_framedata[i].meshinstancebuffer->buffer(),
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
        auto depthimage = std::make_unique<Image>(*m_device,
                m_swapchain->extent().width, m_swapchain->extent().height,
                m_depthformat,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT);
        m_depthimage = std::move(depthimage);

        // if swapchain image count changes during recreate
        // destroy and recreate semaphores as well which depend on swapchain image count.
        if (m_swapchain->images().size() != m_renderfinishedsemaphore.size()) {
            for (size_t i = 0; i < m_renderfinishedsemaphore.size(); ++i) {
                m_renderfinishedsemaphore[i].reset();
            }
            m_renderfinishedsemaphore.resize(m_swapchain->images().size());
            VkSemaphoreCreateInfo info {
                .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            };
            for (size_t i = 0; i < m_renderfinishedsemaphore.size(); ++i) {
                auto semaphore = createUnique<vkDestroySemaphore>(m_device->device(), vkCreateSemaphore, info);
                if (!semaphore) {
                    // return std::unexpected(semaphore.error());
                }
                m_renderfinishedsemaphore[i] = std::move(*semaphore);
            }
        }
        m_framebufferresized = false;
    }

    VkResult Renderer::createDescriptorPool()
    {
        std::array<VkDescriptorPoolSize, 4> poolsizes{};
        poolsizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolsizes[0].descriptorCount = static_cast<uint32_t>(m_framedata.size());
        poolsizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolsizes[1].descriptorCount = static_cast<uint32_t>(m_framedata.size() * 2);
        poolsizes[2].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        poolsizes[2].descriptorCount = 1;
        poolsizes[3].type = VK_DESCRIPTOR_TYPE_SAMPLER;
        poolsizes[3].descriptorCount = 1;

        VkDescriptorPoolCreateInfo poolinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = static_cast<uint32_t>(m_framedata.size() * 3 + 1),
            .poolSizeCount = static_cast<uint32_t>(poolsizes.size()),
            .pPoolSizes = poolsizes.data()
        };

        auto pool = createUnique<vkDestroyDescriptorPool>(m_device->device(), vkCreateDescriptorPool, poolinfo);
        if (!pool) {
            return std::unexpected(pool.error()).error();
        }
        m_descriptorpool = std::move(*pool);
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
            .descriptorPool = m_descriptorpool.handle(),
            .descriptorSetCount = 1,
            .pSetLayouts = m_texturelayout.handlePtr()
        };
        if (!VkCheck(vkAllocateDescriptorSets(m_device->device(), &textureallocinfo, &m_textureset))) {
            return false;
        }
        return true;
    }

    void Renderer::updateTextureDescriptor(VkImageView imageview, VkSampler sampler)
    {
        VkDescriptorImageInfo imageinfo {
            .imageView = imageview,
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        };
        VkDescriptorImageInfo samplerinfo {
            .sampler = sampler
        };
        std::array<VkWriteDescriptorSet, 2> writes{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = m_textureset;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[0].pImageInfo = &imageinfo;

        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = m_textureset;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        writes[1].pImageInfo = &samplerinfo;
        vkUpdateDescriptorSets(m_device->device(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

    std::unique_ptr<Buffer> Renderer::createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage)
    {
        // staging buffer (host visible) -> device local buffer
        auto staging = createBuffer(size, const_cast<void*>(data));
        auto buffer = std::make_unique<Buffer>(*m_device,
                size,
                usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        copyBuffer(*staging, *buffer, size);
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
        m_cubevertexbuffer = createDeviceLocalBuffer(cube.vertices.data(),
                cube.vertices.size() * sizeof(Vertex),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        m_cubeindexbuffer = createDeviceLocalBuffer(cube.indices.data(),
                cube.indices.size() * sizeof(uint32_t),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        m_cubeindexcount = static_cast<uint32_t>(cube.indices.size());
    }

    void Renderer::createCubePipeline()
    {
        auto shader = readShaderFile("shaders/cube.spv");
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

        // cube triangles are CCW from outside, and stay CCW in Vulkan after the projection's Y flip
        auto pipeline = PipelineBuilder{}
        .shader(*shader)
        .vertexInput(bindings, attributes)
        .topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
        .cullMode(VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE)
        .depth(true, true, VK_COMPARE_OP_LESS)
        .deptBias(false)
        .alphablend(false)
        .colorFormats({VK_FORMAT_B8G8R8A8_SRGB})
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
        auto shader = readShaderFile("shaders/debug.spv");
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
        .colorFormats({VK_FORMAT_B8G8R8A8_SRGB})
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
