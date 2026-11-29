#pragma once
#include <glm/glm.hpp>
#include <string>
#include "renderer/renderdata.h"

namespace Lumos
{
    struct Transform
    {
        glm::vec2 position;
        glm::vec2 size;
        float rotation;
    };

    struct Camera
    {
        CameraType cameratype = CameraType::Orthographic;
        float zoom = 1.0f;
        float rotation = 0.0f;

        glm::vec3 target{0.0f};
        float distance = 20.0f;
        float pitch = 55.0f;   // degrees, angle down from horizontal
        float yaw = 45.0f;     // degrees, rotation around the up (Y) axis
        float fov = 45.0f;     // degrees, vertical field of view
        float znear = 0.1f;
        float zfar = 200.0f;

        bool zoomed = false;
    };

    struct Transform3D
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

    struct Sprite
    {
        glm::vec4 color;
        glm::vec4 uvrect;
    };

    struct CameraUBO
    {
        glm::mat4 viewproj = glm::mat4(1.0f);
    };

    struct Model
    {
        glm::mat4 model = glm::mat4(1.0f);
    };

    struct Size
    {
        uint32_t size;
    };

    struct Id
    {
        std::string name;
        uint32_t id;
    };
}// namespace Lumos
