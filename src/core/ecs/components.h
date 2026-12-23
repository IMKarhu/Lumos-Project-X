#pragma once
#include "types.h"
#include <algorithm>
#include <string_view>
#include <glm/glm.hpp>

namespace Lumos
{
    // orbit camera, looks at target from distance (angles in degrees)
    struct Camera
    {
        glm::vec3 target{0.0f};
        f32 distance = 20.0f;
        f32 pitch = 55.0f;   // degrees, angle down from horizontal
        f32 yaw = 45.0f;     // degrees, rotation around the up (Y) axis
        f32 fov = 45.0f;     // degrees, vertical field of view
        f32 znear = 0.1f;
        f32 zfar = 200.0f;
    };

    struct Transform
    {
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};
        glm::vec3 scale{1.0f};
    };

    struct CubeMesh
    {
        glm::vec4 color{1.0f};
        f32 emissive = 0.0f; // 0 = lit normally, 1 = full color regardless of lighting
    };

    struct Name
    {
        static constexpr size_t CAPACITY = 31;
        Name() = default;
        Name(std::string_view name)
        {
            m_size = static_cast<u8>(std::min(name.size(), CAPACITY));
            std::copy_n(name.data(), m_size, m_chars);
            m_chars[m_size] = '\0';
        }

        std::string_view view() const
        {
            return { m_chars, m_size };
        }

        const char* c_str() const
        {
            return m_chars;
        }

        bool operator==(std::string_view other) const
        {
            return view() == other;
        }
    private:
        char m_chars[CAPACITY + 1];
        u8 m_size = 0;
    };

    struct Id
    {
        Name name;
        u32 id;
    };
}// namespace Lumos
