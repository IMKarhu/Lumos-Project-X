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
#include "errorcheck.h"
#include "math/projection.h"
#include "vertex.h"
#include "primitives.h"
#include "engine/overlay.h"
#include "engine/scopedtimer.h"
#include "memory/arenascope.h"
#include "engine/logging.h"
#include <glm/gtc/matrix_transform.hpp>

namespace Lumos
{
    static constexpr u32 MAXMESHINSTANCES = 10000;
    static constexpr u32 MAXDEBUGVERTICES = 65536;
    static constexpr u32 MAXBINDLESSTEXTURES = 1024;
    static constexpr u32 MAXBINDLESSSAMPLERS = 16;

    struct CameraUBO
    {
        glm::mat4 view = glm::mat4(1.0f);
        glm::mat4 proj = glm::mat4(1.0f);
        glm::mat4 viewproj = glm::mat4(1.0f);
        glm::mat4 invviewproj = glm::mat4(1.0f);
        glm::vec4 position;
    };


    namespace
    {
        // compiled shaders live in the build tree, see LUMOS_SHADER_DIR in core/CMakeLists.txt
        std::filesystem::path shaderPath(const char* name)
        {
            return std::filesystem::path(LUMOS_SHADER_DIR) / name;
        }
    }

    static bool createCommandPools(Renderer& renderer) 
    {
        VkCommandPoolCreateInfo poolinfo{};
        poolinfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolinfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolinfo.queueFamilyIndex = renderer.m_device.m_graphicsfamily;
        if (!VkCheck(vkCreateCommandPool(renderer.m_device.m_handle, &poolinfo, nullptr, &renderer.m_commandpool))) {
            return false;
        }
        return true;
    }

    static bool createCommandBuffers(Renderer& renderer) 
    {
        for (auto& data : renderer.m_framedata) {
            VkCommandBufferAllocateInfo allocinfo{};
            allocinfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocinfo.commandPool = renderer.m_commandpool;
            allocinfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocinfo.commandBufferCount = 1;
            if (!VkCheck(vkAllocateCommandBuffers(renderer.m_device.m_handle, &allocinfo, &data.cmdbuf))) {
                return false;
            }
        }
        return true;
    }

    static bool createSyncObjects(Renderer& renderer)
    {
        VkSemaphoreCreateInfo semaphoreinfo{};
        semaphoreinfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceinfo{};
        fenceinfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceinfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (auto& data : renderer.m_framedata) {
            if (!VkCheck(vkCreateSemaphore(renderer.m_device.m_handle, &semaphoreinfo, nullptr, &data.imageavailablesemaphore))) {
                return false;
            }
            if (!VkCheck(vkCreateFence(renderer.m_device.m_handle, &fenceinfo, nullptr, &data.inflightfence))) {
                return false;
            }
        }
        return true;
    }

    static bool createBuffers(Renderer& renderer)
    {
        const VkDeviceSize buffersize = sizeof(CameraUBO);
        for (auto& data : renderer.m_framedata) {
            bool success = createBuffer(renderer.m_device,
                    data.camerabuffer,
                    buffersize,
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

            if (!success) {
                return false;
            }

            success = createBuffer(renderer.m_device,
                    data.meshinstancebuffer,
                    sizeof(GpuMeshInstance) * MAXMESHINSTANCES,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

            if (!success) {
                return false;
            }

            success = createBuffer(renderer.m_device,
                    data.debugvertexbuffer,
                    sizeof(DebugVertex) * MAXDEBUGVERTICES,
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

            if (!success) {
                return false;
            }
        }
        return true;
    }

    static bool createSetLayouts(Renderer& renderer)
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

        if (!VkCheck(vkCreateDescriptorSetLayout(renderer.m_device.m_handle, &info, nullptr, &renderer.m_camerasetlayout))) {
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
        if (!VkCheck(vkCreateDescriptorSetLayout(renderer.m_device.m_handle, &storageinfo, nullptr, &renderer.m_meshinstancesetlayout))) {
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
        if (!VkCheck(vkCreateDescriptorSetLayout(renderer.m_device.m_handle, &texturesamplerinfoo, nullptr, &renderer.m_texturesetlayout))) {
            return false;
        }

        return true;
    }

    static bool createDescriptorPool(Renderer& renderer)
    {
        std::array<VkDescriptorPoolSize, 2> poolsizes{};
        poolsizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        poolsizes[0].descriptorCount = static_cast<u32>(renderer.m_framedata.size());
        poolsizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolsizes[1].descriptorCount = static_cast<u32>(renderer.m_framedata.size());

        VkDescriptorPoolCreateInfo poolinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = static_cast<u32>(renderer.m_framedata.size() * 2),
            .poolSizeCount = static_cast<u32>(poolsizes.size()),
            .pPoolSizes = poolsizes.data()
        };

        if (!VkCheck(vkCreateDescriptorPool(renderer.m_device.m_handle, &poolinfo, nullptr, &renderer.m_descriptorpool))) {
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
        if (!VkCheck(vkCreateDescriptorPool(renderer.m_device.m_handle, &bindlesspoolinfo, nullptr, &renderer.m_bindlesspool))) {
            return false;
        }
        return true;
    }

    static bool allocateCameraDescriptors(Renderer& renderer)
    {
        std::span<VkDescriptorSetLayout> layouts = renderer.m_scratch->array<VkDescriptorSetLayout>(renderer.m_framedata.size());
        std::ranges::fill(layouts, renderer.m_camerasetlayout);

        VkDescriptorSetAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = renderer.m_descriptorpool,
            .descriptorSetCount = static_cast<u32>(renderer.m_camerasets.size()),
            .pSetLayouts = layouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(renderer.m_device.m_handle, &allocinfo, renderer.m_camerasets.data()))) {
            return false;
        }

        std::span<VkDescriptorSetLayout> meshlayouts = renderer.m_scratch->array<VkDescriptorSetLayout>(renderer.m_framedata.size());
        std::ranges::fill(meshlayouts, renderer.m_meshinstancesetlayout);
        VkDescriptorSetAllocateInfo meshallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = renderer.m_descriptorpool,
            .descriptorSetCount = static_cast<u32>(renderer.m_meshinstancesets.size()),
            .pSetLayouts = meshlayouts.data()
        };
        if (!VkCheck(vkAllocateDescriptorSets(renderer.m_device.m_handle, &meshallocinfo, renderer.m_meshinstancesets.data()))) {
            return false;
        }

        VkDescriptorSetAllocateInfo textureallocinfo {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = renderer.m_bindlesspool,
            .descriptorSetCount = 1,
            .pSetLayouts = &renderer.m_texturesetlayout
        };
        if (!VkCheck(vkAllocateDescriptorSets(renderer.m_device.m_handle, &textureallocinfo, &renderer.m_textureset))) {
            return false;
        }
        return true;
    }

    static void writeSets(Renderer& renderer)
    {
        for (size_t i = 0; i < renderer.m_framedata.size(); ++i) {
            VkDescriptorBufferInfo bufinfo {
                .buffer = renderer.m_framedata[i].camerabuffer.m_handle,
                .offset = 0,
                .range = sizeof(CameraUBO)
            };
            VkWriteDescriptorSet write{
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = renderer.m_camerasets[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .pBufferInfo = &bufinfo
            };
            vkUpdateDescriptorSets(renderer.m_device.m_handle, 1, &write, 0, nullptr);

            VkDescriptorBufferInfo meshinfo {
                .buffer = renderer.m_framedata[i].meshinstancebuffer.m_handle,
                .offset = 0,
                .range = VK_WHOLE_SIZE
            };
            VkWriteDescriptorSet meshwrite {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = renderer.m_meshinstancesets[i],
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                .pBufferInfo = &meshinfo
            };
            vkUpdateDescriptorSets(renderer.m_device.m_handle, 1, &meshwrite, 0, nullptr);
        }
    }

    static VkCommandBuffer beginSingleTimeCommands(Renderer& renderer)
    {
        VkCommandBufferAllocateInfo allocinfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = renderer.m_commandpool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1
        };
        VkCommandBuffer cmdbuffer;
        VkCheck(vkAllocateCommandBuffers(renderer.m_device.m_handle, &allocinfo, &cmdbuffer));

        VkCommandBufferBeginInfo begininfo {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        VkCheck(vkBeginCommandBuffer(cmdbuffer, &begininfo));

        return cmdbuffer;
    }

    static void endSingleTimeCommands(Renderer& renderer, VkCommandBuffer cmdbuf)
    {
        vkEndCommandBuffer(cmdbuf);
        VkSubmitInfo submitinfo {
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = 1,
            .pCommandBuffers = &cmdbuf
        };

        VkCheck(vkQueueSubmit(renderer.m_device.m_graphicsqueue, 1, &submitinfo, VK_NULL_HANDLE));
        VkCheck(vkQueueWaitIdle(renderer.m_device.m_graphicsqueue));

        vkFreeCommandBuffers(renderer.m_device.m_handle, renderer.m_commandpool, 1, &cmdbuf);
    }


    static void copyBuffer(Renderer& renderer, Buffer& src, Buffer& dst, VkDeviceSize size)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands(renderer);
        const VkBufferCopy region {
            .srcOffset = 0,
            .dstOffset = 0,
            .size = size
        };
        vkCmdCopyBuffer(cmdbuf, src.m_handle, dst.m_handle, 1, &region);
        endSingleTimeCommands(renderer, cmdbuf);
    }


    static bool createDeviceLocalBuffer(Renderer& renderer, Buffer& buffer, const void* data, VkDeviceSize size, VkBufferUsageFlags usage)
    {
        // staging buffer (host visible) -> device local buffer
        Buffer staging;
        if (!createStagingBuffer(renderer.m_device, staging, size, const_cast<void*>(data))) {
            return false;
        }

        if (!createBuffer(renderer.m_device,
                    buffer,
                    size,
                    usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            destroyBuffer(renderer.m_device, staging);
            return false;
        }
        copyBuffer(renderer, staging, buffer, size);
        destroyBuffer(renderer.m_device, staging);
        return true;
    }


    static bool createCubeMesh(Renderer& renderer)
    {
        bool success = createDeviceLocalBuffer(renderer, renderer.m_cubevertexbuffer, Primitives::CUBEVERTICES.data(),
                sizeof(Primitives::CUBEVERTICES),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

        if (!success) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create cubevertexbuffer");
            return false;
        }
        success = createDeviceLocalBuffer(renderer, renderer.m_cubeindexbuffer, Primitives::CUBEINDICES.data(),
                sizeof(Primitives::CUBEINDICES),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (!success) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create cubeindexbuffer");
            return false;
        }
        renderer.m_cubeindexcount = static_cast<u32>(Primitives::CUBEINDICES.size());
        return true;
    }

    static bool createCubePipeline(Renderer& renderer)
    {
        auto shader = readShaderFile(shaderPath("cube.spv"));
        if (!shader) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, shader.error());
            return false;
        }
        const std::array layouts {
            renderer.m_camerasetlayout,
            renderer.m_meshinstancesetlayout, // set 1: one storage buffer with the instances
            renderer.m_texturesetlayout
        };
        const std::array bindings {
            Vertex::bindingDescription(0, VK_VERTEX_INPUT_RATE_VERTEX)
        };
        const auto attributes = Vertex::attributeDescription();

        const std::array colorformats {
            renderer.m_swapchain.m_colorformat
        };

        const PipelineDescription desc {
            .shader = *shader,
            .bindings = bindings,
            .attributes = attributes,
            .setlayouts = layouts,
            .colorformats = colorformats,
            .depthformat = renderer.m_depthformat,
            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cull = VK_CULL_MODE_BACK_BIT,
            .frontface = VK_FRONT_FACE_COUNTER_CLOCKWISE,
            .depthtest = true,
            .depthbias = false,
            .depthwrite = true,
            .blend = false,
        };

        if(!createPipeline(renderer.m_device, renderer.m_cubepipeline, desc, *renderer.m_scratch)) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create pipeline");
            return false;
        }
        return true;
    }

    static bool createDebugPipeline(Renderer& renderer)
    {
        auto shader = readShaderFile(shaderPath("debug.spv"));
        if (!shader) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, shader.error());
            return false;
        }
        const std::array layouts {
            renderer.m_camerasetlayout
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

        const std::array colorformats {
            renderer.m_swapchain.m_colorformat
        };

        PipelineDescription desc {
            .shader = *shader,
            .bindings = bindings,
            .attributes = attributes,
            .setlayouts = layouts,
            .colorformats = colorformats,
            .depthformat = renderer.m_depthformat,
            .depthop = VK_COMPARE_OP_LESS_OR_EQUAL,
            .topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
            .cull = VK_CULL_MODE_NONE,
            .depthtest = true,
            .depthbias = false,
            .depthwrite = false,
            .blend = false,
        };

        if (!createPipeline(renderer.m_device, renderer.m_debugpipeline, desc, *renderer.m_scratch)) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create a pipeline");
            return false;
        }
        return true;
    }

    void recreateSwapchain(Renderer& renderer)
    {
        i32 width;
        i32 height;
        glm::ivec2 size = framebufferSize(*renderer.m_window);
        while (size.x <= 0 || size.y <= 0) {
            if (shouldWindowClose(*renderer.m_window)) {
                return;
            }
            waitWindowEvents();
            size = framebufferSize(*renderer.m_window);
        }

        VkCheck(vkDeviceWaitIdle(renderer.m_device.m_handle));
        destroySwapChain(renderer.m_device, renderer.m_swapchain);
        renderer.m_swapchainarena.reset();
        if (!createSwapChain(renderer.m_device, renderer.m_swapchain, *renderer.m_window, renderer.m_config.vsync, renderer.m_swapchainarena, *renderer.m_scratch)) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "Failed to recreate swapchain");
            renderer.m_failed = true;
            return;
        }
        destroyImage(renderer.m_device, renderer.m_depthimage);
        bool success = createImage(renderer.m_device, renderer.m_depthimage, {
                .width = renderer.m_swapchain.m_extent.width,
                .height = renderer.m_swapchain.m_extent.height,
                .format = renderer.m_depthformat,
                .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL
                });
        if (!success) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create depth image");
            renderer.m_failed = true;
            return;
        }

        renderer.m_framebufferresized = false;
    }


    void applyPendingVsync(Renderer& renderer)
    {
        if (!renderer.m_pendingvsync) {
            return;
        }
        renderer.m_config.vsync = *renderer.m_pendingvsync;
        renderer.m_pendingvsync.reset();
        recreateSwapchain(renderer);
    }

    static void  transitionImage(VkCommandBuffer cmdbuf, Image& image,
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

    static void transitionImage(VkCommandBuffer cmdbuf, VkImage image,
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

    static void beginSwapchainRendering(Renderer& renderer, VkCommandBuffer cmdbuf)
    {
        VkRenderingAttachmentInfo attachmentinfo {
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = renderer.m_swapchain.m_views[renderer.m_imageindex],
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue {
                .color = {0.1f, 0.1f, 0.1f, 1.0f}
            }
        };

        VkRenderingAttachmentInfo depthinfo {
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = renderer.m_depthimage.m_view,
            .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .clearValue {
                .depthStencil = { 1.0f, 0 }
            }
        };

        VkRenderingInfoKHR renderinfo{};
        renderinfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR;
        renderinfo.renderArea = {.offset = {0, 0}, .extent = renderer.m_swapchain.m_extent};
        renderinfo.layerCount = 1;
        renderinfo.colorAttachmentCount = 1;
        renderinfo.pColorAttachments = &attachmentinfo;
        renderinfo.pDepthAttachment = &depthinfo;

        vkCmdBeginRendering(cmdbuf, &renderinfo);

        u32 width = static_cast<f32>(renderer.m_swapchain.m_extent.width);
        u32 height = static_cast<f32>(renderer.m_swapchain.m_extent.height);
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
    
    static void endSwapchainRendering(VkCommandBuffer cmdbuf)
    {
        vkCmdEndRendering(cmdbuf);
    }


    static bool beginFrame(Renderer& renderer, RenderStats& stats)
    {
        auto& frame = renderer.m_framedata[renderer.m_frameindex];
        {
            ScopedTimer timer(stats.fencems);
            VkCheck(vkWaitForFences(renderer.m_device.m_handle, 1, &frame.inflightfence, VK_TRUE, UINT64_MAX));
        }
        collectGpuTimes(renderer.m_device, renderer.m_gputimer, renderer.m_frameindex, renderer.m_gpuresults);

        VkResult result;
        {
            ScopedTimer timer(stats.acquirems);
            result = vkAcquireNextImageKHR(renderer.m_device.m_handle,
                    renderer.m_swapchain.m_handle,
                    UINT64_MAX,
                    frame.imageavailablesemaphore,
                    VK_NULL_HANDLE,
                    &renderer.m_imageindex);
        }
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            ConsoleLogger logger;
            LS_LOG_INFO(logger, "swapchain out of date");
            recreateSwapchain(renderer);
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
        return true;
    }

    static void endFrame(Renderer& renderer, RenderStats& stats)
    {
        auto& frame = renderer.m_framedata[renderer.m_frameindex];
        std::array<VkSemaphore, 1> signalSemaphores = {
            renderer.m_swapchain.m_renderfinishedsemaphores[renderer.m_imageindex]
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

            VkCheck(vkResetFences(renderer.m_device.m_handle, 1, &frame.inflightfence));

            VkCheck(vkQueueSubmit(renderer.m_device.m_graphicsqueue, 1, &submitinfo, frame.inflightfence));
        }

        {
            ScopedTimer timer(stats.presentms);
            VkPresentInfoKHR presentinfo{};
            presentinfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
            presentinfo.waitSemaphoreCount = 1;
            presentinfo.pWaitSemaphores = signalSemaphores.data();
            VkSwapchainKHR swapChains[] = { renderer.m_swapchain.m_handle };
            presentinfo.swapchainCount = 1;
            presentinfo.pSwapchains = swapChains;
            presentinfo.pImageIndices = &renderer.m_imageindex;
            presentinfo.pResults = nullptr;

            VkResult res = vkQueuePresentKHR(renderer.m_device.m_presentqueue, &presentinfo);
            if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR || renderer.m_framebufferresized) {
                ConsoleLogger logger;
                LS_LOG_INFO(logger, "swapchain out of date, suboptimal or framebuffer was resized");
                recreateSwapchain(renderer);
            }
            else if (res != VK_SUCCESS) {
                throw std::runtime_error("failed to present swapchain image");
            }
        }
        renderer.m_frameindex = (renderer.m_frameindex + 1) % renderer.m_config.framesinflight;
    }

    static void prepareFrame(Renderer& renderer, const RenderData& renderdata)
    {
        if (renderer.m_cubecount > MAXMESHINSTANCES) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{} cubes, only first {} are drawn", renderdata.cubes.size(), MAXMESHINSTANCES));
        }

        renderer.m_cubecount = static_cast<u32>(std::min<size_t>(renderdata.cubes.size(), MAXMESHINSTANCES));

        if (renderer.m_cubecount > 0 ) {
            std::span<GpuMeshInstance> meshinstancespan = 
                mappedSpan<GpuMeshInstance>(renderer.m_framedata[renderer.m_frameindex].meshinstancebuffer, renderer.m_cubecount);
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

        renderer.m_debugvertexcount = static_cast<u32>(std::min<size_t>(renderdata.debuglines.size(), MAXDEBUGVERTICES));
        renderer.m_debugvertexcount -= renderer.m_debugvertexcount % 2;
        if (renderer.m_debugvertexcount > 0) {
            write(renderer.m_framedata[renderer.m_frameindex].debugvertexbuffer, std::span(renderdata.debuglines).first(renderer.m_debugvertexcount));
        }

        const CameraData& camera = renderdata.cameradata;
        CameraUBO ubo{};
        const VkExtent2D extent = renderer.m_swapchain.m_extent;
        const f32 aspect = extent.height > 0
            ? static_cast<f32>(extent.width) / static_cast<f32>(extent.height)
            : 1.0f;
        ubo.view = Math::perspectiveView(camera);
        ubo.proj = Math::perspectiveProjection(camera.fov, aspect, camera.znear, camera.zfar);
        const glm::vec3 eye = Math::orbitPosition(camera.target, camera.distance, camera.pitch, camera.yaw);
        ubo.position = glm::vec4(eye, 1.0f);
        ubo.viewproj = ubo.proj * ubo.view;
        ubo.invviewproj = glm::inverse(ubo.viewproj);
        write(renderer.m_framedata[renderer.m_frameindex].camerabuffer, std::span(&ubo, 1));
    }

    static void recordCommands(Renderer& renderer, VkCommandBuffer cmdbuf, const RenderData& renderdata, RenderStats& stats)
    {
        resetGpuTimer(renderer.m_gputimer, cmdbuf, renderer.m_frameindex);
        beginGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Frame);
        transitionImage(cmdbuf, renderer.m_swapchain.m_images[renderer.m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        transitionImage(cmdbuf, renderer.m_depthimage.m_handle,
                VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT_KHR | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

        beginGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Scene);
        beginSwapchainRendering(renderer, cmdbuf);

        const u32 cubecount = renderer.m_cubecount;
        if (cubecount > 0) {
            vkCmdBindPipeline(cmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, renderer.m_cubepipeline.m_handle);
            const std::array cubesets {
                renderer.m_camerasets[renderer.m_frameindex],
                renderer.m_meshinstancesets[renderer.m_frameindex],
                renderer.m_textureset
            };
            vkCmdBindDescriptorSets(cmdbuf,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    renderer.m_cubepipeline.m_layout,
                    0, static_cast<u32>(cubesets.size()),
                    cubesets.data(),
                    0,
                    nullptr);
            const VkBuffer vertexbuffer = renderer.m_cubevertexbuffer.m_handle;
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &vertexbuffer, &offset);
            vkCmdBindIndexBuffer(cmdbuf, renderer.m_cubeindexbuffer.m_handle, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmdbuf, renderer.m_cubeindexcount, cubecount, 0, 0, 0);
            stats.instances = cubecount;
            ++stats.drawcalls;
        }

        if (renderer.m_debugvertexcount > 0) {
            vkCmdBindPipeline(cmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, renderer.m_debugpipeline.m_handle);

            vkCmdBindDescriptorSets(cmdbuf,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    renderer.m_debugpipeline.m_layout,
                    0, 1,
                    &renderer.m_camerasets[renderer.m_frameindex],
                    0,
                    nullptr);
            const VkBuffer debugbuffer = renderer.m_framedata[renderer.m_frameindex].debugvertexbuffer.m_handle;
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmdbuf, 0, 1, &debugbuffer, &offset);
            vkCmdDraw(cmdbuf, renderer.m_debugvertexcount, 1, 0, 0);
            ++stats.drawcalls;
        }
        endSwapchainRendering(cmdbuf);

        endGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Scene);
        beginGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Ui);
        if (renderer.m_overlay) {
            transitionImage(cmdbuf, renderer.m_swapchain.m_images[renderer.m_imageindex],
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            VkRenderingAttachmentInfo ui {
                .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                    .imageView = renderer.m_swapchain.m_uiviews[renderer.m_imageindex],
                    .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                    .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            };
            VkRenderingInfoKHR renderinfo {
                .sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
                    .renderArea = {.offset = {0, 0}, .extent = renderer.m_swapchain.m_extent},
                    .layerCount = 1,
                    .colorAttachmentCount = 1,
                    .pColorAttachments = &ui,
            };
            vkCmdBeginRendering(cmdbuf, &renderinfo);
            renderer.m_overlay->record(cmdbuf);
            vkCmdEndRendering(cmdbuf);
        }
        endGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Ui);

        transitionImage(cmdbuf, renderer.m_swapchain.m_images[renderer.m_imageindex],
                VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_NONE,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_NONE);

        endGpuScope(renderer.m_gputimer, cmdbuf, renderer.m_frameindex, Scope::Frame);
    }


    bool createRenderer(Renderer& renderer, Window& window, const RendererConfig& config, Allocators::Arena& arena, Allocators::Arena& scratch)
    {
        renderer.m_window = &window;
        renderer.m_config = config;
        renderer.m_swapchainarena = Allocators::Arena{Allocators::KiB(64)};
        renderer.m_scratch = &scratch;

        renderer.m_framedata = arena.array<FrameData>(config.framesinflight);
        renderer.m_camerasets = arena.array<VkDescriptorSet>(config.framesinflight);
        renderer.m_meshinstancesets = arena.array<VkDescriptorSet>(config.framesinflight);
        renderer.m_bindlesssamplers = arena.array<VkSampler>(MAXBINDLESSSAMPLERS);

        if (renderer.m_bindlesssamplers.empty()) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "bindless sampler array is empty. is arena full?");
            return false;
        }

        if (!createDevice(renderer.m_device, window, config, scratch)) {
            return false;
        }

        if (!createSwapChain(renderer.m_device, renderer.m_swapchain, window, config.vsync, renderer.m_swapchainarena, scratch)) {
            destroyRenderer(renderer);
            return false;
        }
        renderer.m_depthformat = findDepthFormat(renderer.m_device);
        bool success = createImage(renderer.m_device,
                                   renderer.m_depthimage, {
                                   .width = renderer.m_swapchain.m_extent.width,
                                   .height = renderer.m_swapchain.m_extent.height,
                                   .format = renderer.m_depthformat,
                                   .usageflags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                   .aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
                                   .tiling = VK_IMAGE_TILING_OPTIMAL
                                   });
        if (!success) {
            destroyRenderer(renderer);
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create depth image");
            return false;
        }

        if (!createGpuTimer(renderer.m_device, renderer.m_gputimer, config.framesinflight)) {
            ConsoleLogger logger;
            LS_LOG_INFO(logger, "failed to create GPU timer");
        }

        if (!createCommandPools(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!createCommandBuffers(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!createSyncObjects(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!createBuffers(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!createSetLayouts(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!createDescriptorPool(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if (!allocateCameraDescriptors(renderer)) {
            destroyRenderer(renderer);
            return false;
        }
        writeSets(renderer);

        if(!createCubeMesh(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if(!createCubePipeline(renderer)) {
            destroyRenderer(renderer);
            return false;
        }

        if(!createDebugPipeline(renderer)) {
            destroyRenderer(renderer);
            return false;
        }
        return true;
    }

    void destroyRenderer(Renderer& renderer)
    {
        VkDevice device = renderer.m_device.m_handle;
        if (device == VK_NULL_HANDLE) {
            return;
        }
        VkCheck(vkDeviceWaitIdle(device));

        for (FrameData& data : renderer.m_framedata) {
            destroyBuffer(renderer.m_device, data.camerabuffer);
            destroyBuffer(renderer.m_device, data.debugvertexbuffer);
            destroyBuffer(renderer.m_device, data.meshinstancebuffer);
            vkDestroySemaphore(device, data.imageavailablesemaphore, nullptr);
            vkDestroyFence(device, data.inflightfence, nullptr);
        }

        destroyBuffer(renderer.m_device, renderer.m_cubevertexbuffer);
        destroyBuffer(renderer.m_device, renderer.m_cubeindexbuffer);
        destroyImage(renderer.m_device, renderer.m_depthimage);

        destroyGpuTimer(renderer.m_device, renderer.m_gputimer);
        destroyPipeline(renderer.m_device, renderer.m_cubepipeline);
        destroyPipeline(renderer.m_device, renderer.m_debugpipeline);
        vkDestroyDescriptorPool(device, renderer.m_bindlesspool, nullptr);
        vkDestroyDescriptorPool(device, renderer.m_descriptorpool, nullptr);
        vkDestroyDescriptorSetLayout(device, renderer.m_camerasetlayout, nullptr);
        vkDestroyDescriptorSetLayout(device, renderer.m_meshinstancesetlayout, nullptr);
        vkDestroyDescriptorSetLayout(device, renderer.m_texturesetlayout, nullptr);
        vkDestroyCommandPool(device, renderer.m_commandpool, nullptr);
        destroySamplerCache(renderer.m_device, renderer.m_samplercache);
        destroySwapChain(renderer.m_device, renderer.m_swapchain);
        renderer.m_swapchainarena.destroy();
        destroyDevice(renderer.m_device);
        renderer = {};
    }

    RenderStats renderFrame(Renderer& renderer, const RenderData& renderdata)
    {
        RenderStats stats{};
        applyPendingVsync(renderer);
        if (renderer.m_failed) {
            return {};
        }

        if (!beginFrame(renderer, stats)) {
            return stats;
        }
        {
            ScopedTimer timer(stats.preparems);
            prepareFrame(renderer, renderdata);
        }
        const VkCommandBuffer cmdbuf = renderer.m_framedata[renderer.m_frameindex].cmdbuf;
        {
            ScopedTimer timer(stats.recordms);
            recordCommands(renderer, cmdbuf, renderdata, stats);
        }
        endFrame(renderer, stats);

        stats.gpuvalid = gpuTimerEnabled(renderer.m_gputimer);
        stats.gpuframes = renderer.m_gpuresults[static_cast<size_t>(Scope::Frame)];
        stats.gpuscenes = renderer.m_gpuresults[static_cast<size_t>(Scope::Scene)];
        stats.gpuuims = renderer.m_gpuresults[static_cast<size_t>(Scope::Ui)];
        return stats;
    }

    void requestVsync(Renderer& renderer, bool enabled)
    {
        if (enabled != renderer.m_config.vsync) {
            renderer.m_pendingvsync = enabled;
        }
    }

    VulkanCtx vulkanContext(const Renderer& renderer)
    {
        return {
            .instance = renderer.m_device.m_instance,
            .pdevice = renderer.m_device.m_phandle,
            .device = renderer.m_device.m_handle,
            .queuefamily = renderer.m_device.m_graphicsfamily,
            .queue = renderer.m_device.m_graphicsqueue,
            .imagecount = static_cast<u32>(renderer.m_swapchain.m_images.size()),
            .colorformat = renderer.m_swapchain.m_colorformat,
            .uiformat = renderer.m_swapchain.m_uiformat,
            .depthformat = renderer.m_depthformat
        };
    }

    void vulkanWaitIdle(Renderer& renderer)
    {
        vkDeviceWaitIdle(renderer.m_device.m_handle);
    }

    u32 registerTexture(Renderer& renderer, const Image& image)
    {
        if (renderer.m_nexttextureidx == MAXBINDLESSTEXTURES) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "too many textures, using the first one instead");
            return 0;
        }

        const u32 index = renderer.m_nexttextureidx++;
        VkDescriptorImageInfo info {
            .imageView = image.m_view,
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        };
        VkWriteDescriptorSet write {
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .dstSet = renderer.m_textureset,
            .dstBinding = 1,
            .dstArrayElement = index,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
            .pImageInfo = &info
        };
        vkUpdateDescriptorSets(renderer.m_device.m_handle, 1, &write, 0, nullptr);
        return index;
    }

    u32 registerSampler(Renderer& renderer, VkSampler sampler)
    {
        for (u32 i = 0; i < renderer.m_bindlesssamplercount; ++i) {
            if (renderer.m_bindlesssamplers[i] == sampler) {
                return i;
            }
        }

        if (renderer.m_bindlesssamplercount == MAXBINDLESSSAMPLERS) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "too many samplers, using the first one instead");
            return 0;
        }

        const u32 index = renderer.m_bindlesssamplercount++;
        renderer.m_bindlesssamplers[index] = sampler;

        VkDescriptorImageInfo info {
            .sampler = sampler
        };

        VkWriteDescriptorSet write {
           .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
           .dstSet = renderer.m_textureset,
           .dstBinding = 0,
           .dstArrayElement = index,
           .descriptorCount = 1,
           .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
           .pImageInfo = &info
        };
        vkUpdateDescriptorSets(renderer.m_device.m_handle, 1, &write, 0, nullptr);
        return index;

    }

    bool createStagingBuffer(Device& device, Buffer& buffer, VkDeviceSize buffersize, const void* data)
    {
        if (!createBuffer(device, buffer, buffersize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
            return false;
        }
        write(buffer, std::span(static_cast<const std::byte*>(data), buffersize));
        return true;
    }

    void transitionImageLayout(Renderer& renderer, const Image& image, VkImageLayout oldlayout, VkImageLayout newlayout)
    {
        VkCommandBuffer cmdbuf = beginSingleTimeCommands(renderer);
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
        endSingleTimeCommands(renderer, cmdbuf);
    }

    void copyBufferToImage(Renderer& renderer, const Buffer& buffer, const Image& image, u32 levelcount, std::span<const VkDeviceSize> leveloffsets)
    {
        const ImageDescription& desc = image.m_description;
        assert(levelcount <= desc.miplevels);
        assert(leveloffsets.size() == levelcount);

        Allocators::ArenaScope scope(*renderer.m_scratch);
        std::span<VkBufferImageCopy> regions = renderer.m_scratch->array<VkBufferImageCopy>(levelcount);
        for (u32 i = 0; i < levelcount; ++i) {
            regions[i] = {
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
            };
        }
        VkCommandBuffer cmdbuf = beginSingleTimeCommands(renderer);
        vkCmdCopyBufferToImage(cmdbuf,
                               buffer.m_handle,
                               image.m_handle,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<u32>(regions.size()),
                               regions.data());
        endSingleTimeCommands(renderer, cmdbuf);
    }
} // namespace Lumos
