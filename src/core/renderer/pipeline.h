#pragma once
#include <vulkan/vulkan.h>
#include <span>
#include <string>
#include <vector>
#include <expected>
#include <filesystem>

#include "types.h"

#include <glm/glm.hpp>
namespace Lumos
{
    namespace Allocators
    {
        class Arena;
    }
    struct Device;

    struct PipelineDescription
    {
        std::span<const u32> shader;
        std::span<const VkVertexInputBindingDescription> bindings;
        std::span<const VkVertexInputAttributeDescription> attributes;
        std::span<const VkDescriptorSetLayout> setlayouts;
        std::span<const VkPushConstantRange> pushranges;
        std::span<const VkFormat> colorformats;
        VkFormat depthformat = VK_FORMAT_UNDEFINED;
        VkCompareOp depthop = VK_COMPARE_OP_LESS;
        VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkCullModeFlags cull = VK_CULL_MODE_BACK_BIT;
        VkFrontFace frontface = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        bool depthtest = true;
        bool depthbias = true;
        bool depthwrite = true;
        bool blend = true;
    };

    struct Pipeline
    {
        VkPipeline m_handle = VK_NULL_HANDLE;
        VkPipelineLayout m_layout = VK_NULL_HANDLE;
    };

    [[nodiscard]] bool createPipeline(Device& device, Pipeline& pipeline, const PipelineDescription& description, Allocators::Arena& scratch, VkPipelineCache cache = VK_NULL_HANDLE);
    void destroyPipeline(Device& device, Pipeline& pipeline);

    //     void bind(VkCommandBuffer cmdbuf);
    //     template<typename T>
    //     void pushconstants(VkCommandBuffer cmdbuf, VkShaderStageFlags stages, const T& value) {
    //         vkCmdPushConstants(cmdbuf, m_layout, stages, 0, sizeof(T), &value);
    //     }
    std::vector<char> readFile(const std::string& filename);
    std::expected<std::vector<u32>, std::string>
    readShaderFile(const std::filesystem::path& filepath);
} //namespace Lumos
