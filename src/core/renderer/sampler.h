#pragma once
#include <expected>
#include <map>
#include <vulkan/vulkan.h>
#include "vkunique.h"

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
    class Device;
    class Sampler
    {
    public:
        static std::expected<Sampler, VkResult> create(Device& device, const SamplerDescription& desc);

        Sampler() = default;
        Sampler(Sampler&& other) noexcept = default;
        Sampler& operator=(Sampler&& other) noexcept = default;

        Sampler(const Sampler&) = delete;
        Sampler& operator=(const Sampler&) = delete;

        [[nodiscard]] VkSampler sampler() const;

    private:
        Sampler(UniqueSampler sampler, SamplerDescription desc);
        UniqueSampler m_sampler;
        SamplerDescription m_desc;
    };

    class SamplerCache
    {
    public:
        explicit SamplerCache(Device& device);
        std::expected<VkSampler, VkResult> get(const SamplerDescription& desc);
    private:
        Device* m_device = nullptr;
        std::map<SamplerDescription, Sampler> m_samplers;
    };
} //namespace Lumos
