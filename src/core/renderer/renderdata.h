#pragma once
#include <vector>
#include <span>
#include <glm/glm.hpp>

namespace Lumos
{
    // orbit camera (angles in degrees)
    struct CameraData
    {
        glm::vec3 target{0.0f};
        float distance = 20.0f;
        float pitch = 55.0f;
        float yaw = 45.0f;
        float fov = 45.0f;
        float znear = 0.1f;
        float zfar = 200.0f;
    };

    // one cube to draw this frame
    struct MeshInstance
    {
        glm::mat4 model{1.0f};
        glm::vec4 color{1.0f};
        glm::uvec4 indices{0};
        float emissive = 0.0f;
    };

    // per-instance GPU data, must match MeshInstance in shader
    struct GpuMeshInstance
    {
        glm::mat4 model{1.0f};
        glm::mat4 normalmatrix{1.0f};
        glm::vec4 color{1.0f};
        glm::vec4 params{0.0f}; // x = emissive
        glm::uvec4 indices{0};
    };

    struct DebugVertex
    {
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f};
    };

    struct RenderData
    {
        CameraData cameradata;
        std::span<const MeshInstance> cubes;
        std::span<const DebugVertex> debuglines;
    };
} //namespace Lumos
