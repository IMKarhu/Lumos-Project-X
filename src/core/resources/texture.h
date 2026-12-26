#pragma once
#include "renderer/image.h"
#include <span>

namespace Lumos
{
    namespace Allocators
    {
        class Arena;
    }
    struct Device;
    struct Renderer;

    struct TextureHandle
    {
        u32 index = 0;
    };

    struct Texture
    {
        Image m_image;
        u32 m_samplerindex = 0;
        const char* m_path = nullptr;
    };

    struct TextureStorage
    {
        Renderer* m_renderer = nullptr;
        Allocators::Arena* m_arena = nullptr;
        std::span<Texture> m_textures;
        u32 m_count = 0;
    };

    [[nodiscard]] bool createTextureStorage(TextureStorage& storage, Renderer& renderer, Allocators::Arena& arena);
    void destroyTextureStorage(TextureStorage& storage);

    bool loadTexture(TextureStorage& storage, const char* path, TextureHandle& handle);
    const Texture& getTexture(const TextureStorage& storage, TextureHandle handle);
} //namespace Lumos
