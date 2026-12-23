#pragma once
#include "resource.h"
#include "renderer/image.h"
#include <filesystem>

namespace Lumos
{
    class Device;
    class Texture : public Resource
    {
    public:
        Texture(const std::string& id, const std::filesystem::path& filepath);
        ~Texture() override;

        [[nodiscard]] const Image& image() const;
        [[nodiscard]] VkSampler sampler() const;
        const uint32_t width() const;
        const uint32_t height() const;

        bool loadResource(ResourceManager& manager) override;
        bool unloadResource() override;
    private:
        std::filesystem::path m_filepath;
        uint32_t m_width = 0;
        uint32_t m_height = 0;
        uint32_t m_textureindex = 0;
        uint32_t m_samplerindex = 0;
        Image m_image;
        VkSampler m_sampler = VK_NULL_HANDLE;
        Device* m_device = nullptr;
    };
} //namespace Lumos
