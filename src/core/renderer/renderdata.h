#pragma once
#include <vector>
#include <glm/glm.hpp>

namespace Lumos
{
    enum class CameraType
    {
        Orthographic,
        Perspective
    };
    struct CameraData
    {
        CameraType cameratype = CameraType::Orthographic;
        // orthographic: xy = position, size = visible area in world units
        glm::vec3 position{0.0f};
        glm::vec2 size{1.0f};
        float zoom = 1.0f;
        float rotation = 0.0f;

        // perspective (angles in degrees)
        glm::vec3 target{0.0f};
        float distance = 20.0f;
        float pitch = 55.0f;
        float yaw = 45.0f;
        float fov = 45.0f;
        float znear = 0.1f;
        float zfar = 200.0f;
    };

    struct RenderObject
    {
        glm::vec2 position;
        glm::vec2 size;
        float rotation = 0.0f;
        glm::vec4 color;
        glm::vec4 uvrect{0.0f, 0.0f, 1.0f, 1.0f};
        uint32_t textureindex = 0;
        uint32_t samplerindex = 0;
    };

    struct GpuEntity
    {
        glm::vec4 positionAndsize{};
        glm::vec4 rotationdata{};
        glm::vec4 color{1.0f};
        glm::vec4 uvrect{0.0f, 0.0f, 1.0f, 1.0f};
        glm::uvec4 indices{0};
    };

    // one cube to draw this frame
    struct MeshInstance
    {
        glm::mat4 model{1.0f};
        glm::vec4 color{1.0f};
        float emissive = 0.0f;
    };

    // per-instance GPU data, must match MeshInstance in shader
    struct GpuMeshInstance
    {
        glm::mat4 model{1.0f};
        glm::mat4 normalmatrix{1.0f};
        glm::vec4 color{1.0f};
        glm::vec4 params{0.0f}; // x = emissive
    };

    struct DebugVertex
    {
        glm::vec3 position{0.0f};
        glm::vec3 color{1.0f};
    };

    struct RenderData
    {
        CameraData cameradata;
        std::vector<RenderObject> renderobjects;
        std::vector<MeshInstance> cubes;
        std::vector<DebugVertex> debuglines;
    };

    struct ObjectPushConstant
    {
        glm::vec2 position{};
        glm::vec2 size{1.0f};
        float rotation = 0.0f;
    };

    struct GridPushConstant
    {
        glm::vec4 majorcolor = {0.50f, 0.50f, 0.50f, 0.30f};
        glm::vec4 minorcolor = {0.60f, 0.60f, 0.60f, 0.60f};
        glm::vec4 cell = {1.0f, 10.0f, 8.0f, 0.0f}; //x = size, y = major every, z = fade start, w = fade end
    };
} //namespace Lumos
