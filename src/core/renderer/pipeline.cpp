#include "pipeline.h"
#include "device.h"
#include "memory/arenascope.h"
#include "errorcheck.h"
#include <fstream>
#include <cassert>
#include <array>
#include <span>

namespace Lumos
{
    struct ScopedModule {
        explicit ScopedModule(VkDevice device) : m_device(device) {}
        ~ScopedModule()
        {
            if (m_module) {
                vkDestroyShaderModule(m_device, m_module, nullptr);
            }
        }
        VkDevice m_device;
        VkShaderModule m_module = VK_NULL_HANDLE;
    };

    VkResult shaderModule(VkDevice device, const std::span<const uint32_t> buffer, VkShaderModule& module)
    {
        VkShaderModuleCreateInfo moduleinfo{
            .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize = buffer.size_bytes(),
            .pCode = buffer.data()
        };
        VkShaderModule shadermodule;
        return vkCreateShaderModule(device, &moduleinfo, nullptr, &module);
    }

    bool createPipeline(Device& device, Pipeline& pipeline, const PipelineDescription& description, Allocators::Arena& scratch, VkPipelineCache cache)
    {
        assert(!description.shader.empty());
        Allocators::ArenaScope scope(scratch);

        ScopedModule scopedmodule{device.m_handle};
        if(!VkCheck(shaderModule(device.m_handle, description.shader, scopedmodule.m_module))) {
            return false;
        }

        VkPipelineShaderStageCreateInfo vertexShaderStageCI {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = scopedmodule.m_module,
            .pName = "vertMain",
        };

        VkPipelineShaderStageCreateInfo fragmentShaderStageCI {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = scopedmodule.m_module,
            .pName = "fragMain"
        };
        const std::array stages {
            vertexShaderStageCI,
            fragmentShaderStageCI
        };

        VkPipelineVertexInputStateCreateInfo vertexinputinfo {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .vertexBindingDescriptionCount = static_cast<u32>(description.bindings.size()),
            .pVertexBindingDescriptions = description.bindings.data(),
            .vertexAttributeDescriptionCount = static_cast<u32>(description.attributes.size()),
            .pVertexAttributeDescriptions = description.attributes.data()
        };

        VkPipelineInputAssemblyStateCreateInfo inputassembly {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .topology = description.topology,
            .primitiveRestartEnable = VK_FALSE
        };

        const std::array dynamicstates {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
            VK_DYNAMIC_STATE_DEPTH_BIAS
        };

        VkPipelineDynamicStateCreateInfo dynamiccreateinfo {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .dynamicStateCount = description.depthbias ? static_cast<uint32_t>(dynamicstates.size()) : 2u,
            .pDynamicStates = dynamicstates.data()
        };

        VkPipelineViewportStateCreateInfo viewportstate {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount = 1,
            .scissorCount = 1
        };

        VkPipelineRasterizationStateCreateInfo rasterizer {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .depthClampEnable = VK_FALSE,
            .rasterizerDiscardEnable = VK_FALSE,
            .polygonMode = VK_POLYGON_MODE_FILL,
            .cullMode = description.cull,
            .frontFace = description.frontface,
            .depthBiasEnable = description.depthbias,
            .depthBiasConstantFactor = 0.0f, // Optional
            .depthBiasClamp = 0.0f, // Optional
            .depthBiasSlopeFactor = 0.0f, // Optional
            .lineWidth = 1.0f
        };

        VkPipelineMultisampleStateCreateInfo multisampling {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable = VK_FALSE,
            .minSampleShading = 1.0f, // Optional
            .pSampleMask = nullptr, // Optional
            .alphaToCoverageEnable = VK_FALSE, // Optional
            .alphaToOneEnable = VK_FALSE // Optional
        };

        VkPipelineDepthStencilStateCreateInfo depthsampling {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable = description.depthtest,
            .depthWriteEnable = description.depthwrite,
            .depthCompareOp = description.depthop
        };

        VkPipelineColorBlendAttachmentState colorblendattachment {
            .blendEnable = description.blend,
            .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
            .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
            .colorBlendOp = VK_BLEND_OP_ADD,
            .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
            .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
            .alphaBlendOp = VK_BLEND_OP_ADD,
            .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
        };

        std::span<VkPipelineColorBlendAttachmentState> blendattachments = scratch.array<VkPipelineColorBlendAttachmentState>(description.colorformats.size());
        std::ranges::fill(blendattachments, colorblendattachment);
        VkPipelineColorBlendStateCreateInfo colorblending {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .logicOpEnable = VK_FALSE,
            .logicOp = VK_LOGIC_OP_COPY, // Optional
            .attachmentCount = static_cast<u32>(description.colorformats.size()),
            .pAttachments = blendattachments.data(),
            .blendConstants = { // optional
                0.0f,
                0.0f,
                0.0f,
                0.0f
            }
        };

        VkPipelineRenderingCreateInfo renderinginfo {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .colorAttachmentCount = static_cast<u32>(description.colorformats.size()),
            .pColorAttachmentFormats = description.colorformats.data(),
            .depthAttachmentFormat = description.depthformat
        };

        /*
         * layout
         */
        VkPipelineLayoutCreateInfo info{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .setLayoutCount = static_cast<u32>(description.setlayouts.size()),
            .pSetLayouts = description.setlayouts.data(),
            .pushConstantRangeCount = static_cast<u32>(description.pushranges.size()),
            .pPushConstantRanges = description.pushranges.data()
        };
        if(!VkCheck(vkCreatePipelineLayout(device.m_handle, &info, nullptr, &pipeline.m_layout))) {
            return false;
        }

        VkGraphicsPipelineCreateInfo pipelineinfo {
            .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .pNext = &renderinginfo,
            .stageCount = static_cast<uint32_t>(stages.size()),
            .pStages = stages.data(),
            .pVertexInputState = &vertexinputinfo,
            .pInputAssemblyState = &inputassembly,
            .pViewportState = &viewportstate,
            .pRasterizationState = &rasterizer,
            .pMultisampleState = &multisampling,
            .pDepthStencilState = &depthsampling,
            .pColorBlendState = &colorblending,
            .pDynamicState = &dynamiccreateinfo,
            .layout = pipeline.m_layout,
            .renderPass = nullptr,
            .subpass = 0,
            .basePipelineHandle = VK_NULL_HANDLE, // Optional
            .basePipelineIndex = -1 // Optional
        };

        if (!VkCheck(vkCreateGraphicsPipelines(device.m_handle, cache, 1, &pipelineinfo, nullptr, &pipeline.m_handle))) {
            destroyPipeline(device, pipeline);
            return false;
        }

        return true;
    }

    void destroyPipeline(Device& device, Pipeline& pipeline)
    {
        vkDestroyPipeline(device.m_handle, pipeline.m_handle, nullptr);
        vkDestroyPipelineLayout(device.m_handle, pipeline.m_layout, nullptr);
        pipeline = {};
    }

    std::vector<char> readFile(const std::string& filename)
    {
        std::ifstream file(filename, std::ios::ate | std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("failed to open shader file");
        }
        size_t filesize = (size_t)file.tellg();
        std::vector<char> buffer(filesize);
        file.seekg(0);
        file.read(buffer.data(), filesize);
        file.close();
        return buffer;
    }
    std::expected<std::vector<u32>, std::string>
    readShaderFile(const std::filesystem::path& filepath)
    {
        std::ifstream file(filepath, std::ios::ate | std::ios::binary);
        if (!file.is_open()) {
            return std::unexpected("failed to open: "+ filepath.string());
        }
        
        const auto size = static_cast<size_t>(file.tellg());
        if (size == 0 || size % sizeof(uint32_t) != 0) {
            return std::unexpected(filepath.string() + ": size is not multiple of 4");
        }
        std::vector<uint32_t> buffer(size / sizeof(uint32_t));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(size));
        constexpr uint32_t kSpirvMagic = 0x07230203; //some random magic number that AI gave me when I was debugging a bug
        if (buffer[0] != kSpirvMagic) {
            return std::unexpected(filepath.string() + ": not a SPIR-V file");
        }
        return buffer;
    }
} //namespace Lumos
