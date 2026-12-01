#include "sampler.h"
#include "device.h"
#include <cassert>
#include <utility>

namespace Lumos
{
    static VkFilter filterHelper(FilterMode filtermode)
    {
        switch(filtermode)
        {
            case Lumos::FilterMode::Linear:
                return VK_FILTER_LINEAR;
            case Lumos::FilterMode::Nearest:
                return VK_FILTER_NEAREST;
            default:
                std::unreachable();
        }
    }

    static VkBool32 anisotropy(bool enable)
    {
        if (enable) {
            return VK_TRUE;
        }
        return VK_FALSE;
    }

    static VkSamplerAddressMode addressmodeHelper(AddressMode addressmode)
    {
        switch(addressmode)
        {
            case Lumos::AddressMode::ClampToEdge:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case Lumos::AddressMode::MirrorRepeat:
                return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case Lumos::AddressMode::Repeat:
                return VK_SAMPLER_ADDRESS_MODE_REPEAT;
            default:
                std::unreachable();
        }
    }

    static VkSamplerMipmapMode mipmapmodeHelper(MipMapMode mipmapmode)
    {
        switch(mipmapmode)
        {
            case Lumos::MipMapMode::Nearest:
                return VK_SAMPLER_MIPMAP_MODE_NEAREST;
            case Lumos::MipMapMode::Linear:
                return VK_SAMPLER_MIPMAP_MODE_LINEAR;
            default:
                std::unreachable();
        }
    }

    std::expected<Sampler, VkResult> Sampler::create(Device& device, const SamplerDescription& desc)
    {
        VkPhysicalDeviceProperties pdeviceproperties{};
        vkGetPhysicalDeviceProperties(device.pdevice(), &pdeviceproperties);
        VkSamplerCreateInfo samplerinfo {
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter = filterHelper(desc.magfilter),
            .minFilter = filterHelper(desc.minfilter),
            .mipmapMode = mipmapmodeHelper(desc.mipmapmode),
            .addressModeU = addressmodeHelper(desc.addressmodeu),
            .addressModeV = addressmodeHelper(desc.addressmodev),
            .addressModeW = addressmodeHelper(desc.addressmodew),
            .anisotropyEnable = anisotropy(desc.enableanisotropy),
            .maxAnisotropy = pdeviceproperties.limits.maxSamplerAnisotropy,
            .compareEnable = VK_FALSE,
            .compareOp = VK_COMPARE_OP_ALWAYS,
            .minLod = 0.0f,
            .maxLod = desc.maxlod,
            .borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
            .unnormalizedCoordinates = VK_FALSE
        };

        auto sampler = createUnique<vkDestroySampler>(device.device(), vkCreateSampler, samplerinfo);
        if (!sampler) {
            return std::unexpected(sampler.error());
        }
        return Sampler(std::move(*sampler), desc);
    }

    VkSampler Sampler::sampler() const
    {
        return m_sampler.handle();
    }

    Sampler::Sampler(UniqueSampler sampler, SamplerDescription desc)
        : m_sampler{std::move(sampler)}
        , m_desc(desc) {}


        /*cache*/
        SamplerCache::SamplerCache(Device& device) : m_device(&device) {}

        std::expected<VkSampler, VkResult> SamplerCache::get(const SamplerDescription& desc)
        {
            if (auto it = m_samplers.find(desc); it != m_samplers.end()) {
                return it->second.sampler();
            }
            auto sampler = Sampler::create(*m_device, desc);
            if (!sampler) {
                return std::unexpected(sampler.error());
            }
            auto [it, inserted] = m_samplers.emplace(desc, std::move(*sampler));
            return it->second.sampler();
        }
} //namespace Lumos
