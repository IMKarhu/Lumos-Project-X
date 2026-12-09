#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <string>

namespace Lumos
{
    // orbit camera, looks at target from distance (angles in degrees)
    struct Camera
    {
        glm::vec3 target{0.0f};
        float distance = 20.0f;
        float pitch = 55.0f;   // degrees, angle down from horizontal
        float yaw = 45.0f;     // degrees, rotation around the up (Y) axis
        float fov = 45.0f;     // degrees, vertical field of view
        float znear = 0.1f;
        float zfar = 200.0f;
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
        float emissive = 0.0f; // 0 = lit normally, 1 = full color regardless of lighting
    };

    struct Id
    {
        std::string name;
        uint32_t id;
    };
}// namespace Lumos
