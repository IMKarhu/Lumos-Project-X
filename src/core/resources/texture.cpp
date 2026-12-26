#include "texture.h"
#include <memory>
#include "renderer/renderer.h"
#include "engine/logging.h"
#include "memory/arenascope.h"
#include "ktx.h"
#include "ktxvulkan.h"
#include <cassert>

namespace Lumos
{
    struct KtxDelete
    {
        void operator()(ktxTexture* tex) const {
            ktxTexture_Destroy(tex);
        }
    };
    using ktxPtr = std::unique_ptr<ktxTexture, KtxDelete>;

    static ktxTexture* openKtx(const char* path)
    {
        ktxTexture* texture = nullptr;
        const KTX_error_code ktxresult = ktxTexture_CreateFromNamedFile(path,
                KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT,
                &texture);

        if (ktxresult != KTX_SUCCESS) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("failed to load ktx texture {}: {}", path, ktxErrorString(ktxresult)));
            return nullptr;
        }
        return texture;
    }

    static bool transcode(ktxTexture* ktx, const char* path)
    {
        if (ktx->classId != ktxTexture2_c) {
            return true;
        }
        ktxTexture2* ktx2 = reinterpret_cast<ktxTexture2*>(ktx);
        if (!ktxTexture2_NeedsTranscoding(ktx2)) {
            return true;
        }
        if (const KTX_error_code result = ktxTexture2_TranscodeBasis(ktx2, KTX_TTF_RGBA32, 0);
                result != KTX_SUCCESS) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("failed to transcode texture: {}", ktxErrorString(result)));
            return false;
        }
        return true;
    }

    static bool uploadImage(Renderer& renderer, ktxTexture* ktx, VkFormat format, Image& image)
    {
        Allocators::ArenaScope scope(*renderer.m_scratch);
        std::span<VkDeviceSize> offsets = renderer.m_scratch->array<VkDeviceSize>(ktx->numLevels);
        if (offsets.empty()) {
            return false;
        }

        for (u32 i = 0; i < offsets.size(); ++i) {
            ktx_size_t offset = 0;
            ktxTexture_GetImageOffset(ktx, i, 0, 0, &offset);
            offsets[i] = offset;
        }

        const ImageDescription desc {
            .width = ktx->baseWidth,
            .height = ktx->baseHeight,
            .format = format,
            .usageflags = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            .miplevels = ktx->numLevels
        };

        if (!createImage(renderer.m_device, image, desc)) {
            return false;
        }

        Buffer staging;
        if (!createStagingBuffer(renderer.m_device, staging, ktxTexture_GetDataSize(ktx), ktxTexture_GetData(ktx))) {
            destroyImage(renderer.m_device, image);
            return false;
        }

        transitionImageLayout(renderer, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        copyBufferToImage(renderer, staging, image, ktx->numLevels, offsets);
        transitionImageLayout(renderer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        destroyBuffer(renderer.m_device, staging);
        return true;
    }

    static bool createTexture(Renderer& renderer, ktxTexture* ktx, const char* path, Texture& texture)
    {
        if (ktx->numDimensions != 2 || ktx->isArray || ktx->isCubemap) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: only normal 2D textures are supported", path));
            return false;
        }

        if (!transcode(ktx, path)) {
            return false;
        }

        const VkFormat format = ktxTexture_GetVkFormat(ktx);
        if (format == VK_FORMAT_UNDEFINED) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: no vulkan format", path));
            return false;
        }

        VkSampler sampler = VK_NULL_HANDLE;
        if (!getSampler(renderer.m_device, renderer.m_samplercache, sampler, { .maxlod = VK_LOD_CLAMP_NONE })) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: failed to get sampler", path));
            return false;
        }

        if (!uploadImage(renderer, ktx, format, texture.m_image)) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: failed to upload image", path));
            return false;
        }
        texture.m_samplerindex = registerSampler(renderer, sampler);
        return true;
    }

    bool createTextureStorage(TextureStorage& storage, Renderer& renderer, Allocators::Arena& arena)
    {
        storage.m_renderer = &renderer;
        storage.m_arena = &arena;
        storage.m_textures = arena.array<Texture>(renderer.m_config.maxtextures);
        return !storage.m_textures.empty();
    }

    void destroyTextureStorage(TextureStorage& storage)
    {
        if (storage.m_count == 0) {
            return;
        }

        vulkanWaitIdle(*storage.m_renderer);
        for (Texture& tex : storage.m_textures.first(storage.m_count)) {
            destroyImage(storage.m_renderer->m_device, tex.m_image);
        }
        storage = {};
    }

    bool loadTexture(TextureStorage& storage, const char* path, TextureHandle& handle)
    {
        handle = {};
        for (u32 i = 0; i < storage.m_count; ++i) {
            if (std::strcmp(storage.m_textures[i].m_path, path) == 0) {
                handle.index = i;
                return true;
            }
        }
        if (storage.m_count == storage.m_textures.size()) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: every texture slot is in use", path));
            return false;
        }

        ktxTexture* ktx = openKtx(path);
        if (!ktx) {
            return false;
        }

        Texture texture;
        const bool success = createTexture(*storage.m_renderer, ktx, path, texture);
        ktxTexture_Destroy(ktx);
        if (!success) {
            return false;
        }

        const size_t length = std::strlen(path) + 1;
        std::span<char> copystring = storage.m_arena->array<char>(length);
        if (copystring.empty()) {
            ConsoleLogger logger;
            LS_LOG_ERROR(logger, std::format("{}: engine arena is full", path));
            destroyImage(storage.m_renderer->m_device, texture.m_image);
            return false;
        }

        std::memcpy(copystring.data(), path, length);
        texture.m_path = copystring.data();

        handle.index = storage.m_count++;
        storage.m_textures[handle.index] = texture;
        writeTexture(*storage.m_renderer, handle.index, texture.m_image);
        return true;
    }

    const Texture& getTexture(const TextureStorage& storage, TextureHandle handle)
    {
        assert(handle.index < storage.m_count);
        return storage.m_textures[handle.index];
    }
} //namespace Lumos
