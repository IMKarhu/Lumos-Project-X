#pragma once
#include <vulkan/vulkan.h>
#include "types.h"
#include <array>

namespace Lumos
{
    enum class FilterMode
    {
        Linear,
        Nearest
    };

    enum class AddressMode
    {
        Repeat,
        MirrorRepeat,
        ClampToEdge
    };

    enum class MipMapMode
    {
        Nearest,
        Linear
    };

    struct SamplerDescription
    {
        FilterMode minfilter = FilterMode::Nearest;
        FilterMode magfilter = FilterMode::Nearest;
        MipMapMode mipmapmode = MipMapMode::Nearest;
        AddressMode addressmodeu = AddressMode::ClampToEdge;
        AddressMode addressmodev = AddressMode::ClampToEdge;
        AddressMode addressmodew = AddressMode::ClampToEdge;
        bool enableanisotropy = false;
        float maxlod = 0.0f;

        auto operator<=>(const SamplerDescription&) const = default;
    };
    struct Device;

    [[nodiscard]] bool createSampler(Device& device, VkSampler& sampler, const SamplerDescription& description);

    struct SamplerCache
    {
        static constexpr u32 MAXSAMPLERS = 16;
        std::array<SamplerDescription, MAXSAMPLERS> m_descriptions;
        std::array<VkSampler, MAXSAMPLERS> m_samplers;
        u32 m_count = 0;
    };

    [[nodiscard]] bool getSampler(Device& device, SamplerCache& cache, VkSampler& sampler, const SamplerDescription& description);
    void destroySamplerCache(Device& device, SamplerCache& cache);
} //namespace Lumos
