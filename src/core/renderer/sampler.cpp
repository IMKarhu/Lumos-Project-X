#include "sampler.h"
#include "device.h"
#include "engine/logging.h"
#include "errorcheck.h"
#include <cassert>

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

    bool createSampler(Device& device, VkSampler& sampler, const SamplerDescription& description)
    {
        VkPhysicalDeviceProperties pdeviceproperties{};
        vkGetPhysicalDeviceProperties(device.m_phandle, &pdeviceproperties);
        VkSamplerCreateInfo samplerinfo {
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter = filterHelper(description.magfilter),
            .minFilter = filterHelper(description.minfilter),
            .mipmapMode = mipmapmodeHelper(description.mipmapmode),
            .addressModeU = addressmodeHelper(description.addressmodeu),
            .addressModeV = addressmodeHelper(description.addressmodev),
            .addressModeW = addressmodeHelper(description.addressmodew),
            .anisotropyEnable = anisotropy(description.enableanisotropy),
            .maxAnisotropy = pdeviceproperties.limits.maxSamplerAnisotropy,
            .compareEnable = VK_FALSE,
            .compareOp = VK_COMPARE_OP_ALWAYS,
            .minLod = 0.0f,
            .maxLod = description.maxlod,
            .borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
            .unnormalizedCoordinates = VK_FALSE
        };

        if (!VkCheck(vkCreateSampler(device.m_handle, &samplerinfo, nullptr, &sampler))) {
            return false;
        }
        return true;
    }

    bool getSampler(Device& device, SamplerCache& cache, VkSampler& sampler, const SamplerDescription& description)
    {
        for (u32 i = 0; i < cache.m_count; ++i) {
            sampler = cache.m_samplers[i];
            return true;
        }

        if (cache.m_count == SamplerCache::MAXSAMPLERS) {
            ConsoleLogger logger;
            LS_LOG_INFO(logger, "Sampler cache is full");
            return false;
        }

        if (!createSampler(device, sampler, description)) {
            return false;
        }

        cache.m_descriptions[cache.m_count] = description;
        cache.m_samplers[cache.m_count] = sampler;
        ++cache.m_count;
        return true;
    }

    void destroySamplerCache(Device& device, SamplerCache& cache)
    {
        for (u32 i = 0; i < cache.m_count; ++i) {
            vkDestroySampler(device.m_handle, cache.m_samplers[i], nullptr);
        }
        cache = {};
    }

} //namespace Lumos
