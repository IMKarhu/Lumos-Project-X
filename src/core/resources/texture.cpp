#include "texture.h"
#include <memory>
#include <print>
#include "renderer/renderer.h"
#include "resourcemanager.h"
#include "engine/logging.h"
#include "ktx.h"
#include "ktxvulkan.h"

namespace Lumos
{
    namespace
    {
        struct KtxDelete
        {
            void operator()(ktxTexture* tex) const {
                ktxTexture_Destroy(tex);
            }
        };
        using ktxPtr = std::unique_ptr<ktxTexture, KtxDelete>;
    }

    Texture::Texture(const std::string& id, const std::filesystem::path& filepath)
        : Resource(id)
        , m_filepath(filepath) {}


    Texture::~Texture()
    {
        unload();
    }

    const Image& Texture::image() const
    {
        return m_image;
    }
    VkSampler Texture::sampler() const
    {
        return m_sampler;
    }

    const uint32_t Texture::width() const
    {
        return m_width;
    }

    const uint32_t Texture::height() const
    {
        return m_height;
    }

    bool Texture::loadResource(ResourceManager& manager)
    {
        Renderer& renderer = manager.renderer();
        m_device = &renderer.m_device;
        const std::string filepath = m_filepath.string();
        ktxTexture* texture = nullptr;
        const KTX_error_code ktxresult = ktxTexture_CreateFromNamedFile(filepath.c_str(),
                KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT,
                &texture);

        if (ktxresult != KTX_SUCCESS) {
            std::println("failed to load ktx texture {}: {}", filepath, ktxErrorString(ktxresult));
            return false;
        }
        ktxPtr ktx{texture};
        std::println("texture size: {}x{}", texture->baseWidth, texture->baseHeight);
        if (ktx->classId == ktxTexture2_c) {
            auto* ktx2 = reinterpret_cast<ktxTexture2*>(ktx.get());
            if (ktxTexture2_NeedsTranscoding(ktx2)) {
                if (const KTX_error_code result = ktxTexture2_TranscodeBasis(ktx2, KTX_TTF_RGBA32, 0);
                        result != KTX_SUCCESS) {
                    std::println("failed to transcode texture: {}", ktxErrorString(result));
                    return false;
                }

            }
        }
        VkFormat format = ktxTexture_GetVkFormat(ktx.get());
        if (format == VK_FORMAT_UNDEFINED) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("no vulkan format: {}", filepath));
            return false;
        }
        const uint32_t levels = ktx->numLevels;
        const uint32_t layers = ktx->numLayers;
        Buffer staging;
        if (!createStagingBuffer(*m_device, staging, ktxTexture_GetDataSize(ktx.get()), ktxTexture_GetData(ktx.get()))) {
            destroyBuffer(*m_device, staging);
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create staging buffer for texture");
            return false;
        }
        VkImageViewType viewtype = VK_IMAGE_VIEW_TYPE_2D;
        MipMapMode mipmapmode = MipMapMode::Nearest;
        float maxlod = 0.0f;
        if (ktx->isCubemap) {
            viewtype = VK_IMAGE_VIEW_TYPE_CUBE;
        } else if (layers > 1) {
            viewtype = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            mipmapmode = MipMapMode::Linear;
            maxlod = VK_LOD_CLAMP_NONE;
        }
        uint32_t width = texture->baseWidth;
        uint32_t height = texture->baseHeight;

        ImageDescription desc {
            .width = width,
            .height = height,
            .format = format,
            .usageflags = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            .miplevels = levels,
            .arraylayers = layers,
            .viewtype = viewtype,
            .flags = static_cast<VkImageCreateFlags>(ktx->isCubemap ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0)
        };
        Image image;
        if (!createImage(*m_device, image, desc)) {
            destroyBuffer(*m_device, staging);
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to create image in texture");
            return false;
        }
        std::vector<VkDeviceSize> offsets(levels);
        for (uint32_t i = 0; i < levels; ++i) {
            ktx_size_t offset = 0;
            ktxTexture_GetImageOffset(ktx.get(), i, 0, 0, &offset);
            offsets[i] = offset;
        }
        transitionImageLayout(renderer, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        copyBufferToImage(renderer, staging, image, levels, offsets);
        transitionImageLayout(renderer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        SamplerDescription samplerdesc {
            .minfilter = FilterMode::Nearest,
            .magfilter = FilterMode::Nearest,
            .mipmapmode = mipmapmode,
            .addressmodeu = AddressMode::ClampToEdge,
            .addressmodev = AddressMode::ClampToEdge,
            .addressmodew = AddressMode::ClampToEdge,
            .enableanisotropy = false,
            .maxlod = maxlod
        };
        VkSampler sampler = VK_NULL_HANDLE;
        if (!getSampler(*m_device, renderer.m_samplercache, sampler, samplerdesc)) {
            destroyImage(*m_device, image);
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, "failed to get or create sampler for texture");
            return false;
        }

        destroyBuffer(*m_device, staging);
        m_image = image;
        m_sampler = sampler;
        m_width = width;
        m_height = height;
        m_textureindex = registerTexture(renderer, m_image);
        m_samplerindex = registerSampler(renderer, m_sampler);

        return true;
    }

    bool Texture::unloadResource()
    {
        destroyImage(*m_device, m_image);
        // Do we need to "unload" anything here?
        // images destructor should be called automatically
        // when textures destructor is called
        return true;
    }
} //namespace Lumos
