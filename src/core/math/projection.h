#pragma once
#include <glm/glm.hpp>
#include <glm/gtc//matrix_transform.hpp>
#include <cmath>
#include "renderer/renderdata.h"
#include "types.h"

namespace Lumos::Math
{
    inline glm::mat4 modelMatrix2(const glm::vec3& position, const glm::vec3& rotation, const glm::vec3& scale)
    {
        constexpr f32 toradians = 0.01745329251994329577f;
        const f32 cy = std::cos(rotation.y * toradians);
        const f32 sy = std::sin(rotation.y * toradians);
        const f32 cx = std::cos(rotation.x * toradians);
        const f32 sx = std::sin(rotation.x * toradians);
        const f32 cz = std::cos(rotation.z * toradians);
        const f32 sz = std::sin(rotation.z * toradians);

        // each line is one column: x axis, y axis, z axis, position
        return glm::mat4(
                (cy * cz + sy * sx * sz) * scale.x, cx * sz * scale.x, (cy * sx * sz - sy * cz) * scale.x, 0.0f,
                (sy * sx * cz - cy * sz) * scale.y, cx * cz * scale.y, (sy * sz + cy * sx * cz) * scale.y, 0.0f,
                sy * cx * scale.z, -sx * scale.z, cy * cx * scale.z, 0.0f,
                position.x, position.y, position.z, 1.0f);
    }

    inline glm::mat4 normalMatrix(const glm::mat4& model)
    {
        const f32* m = &model[0][0];
        const f32 x = 1.0f / (m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        const f32 y = 1.0f / (m[4] * m[4] + m[5] * m[5] + m[6] * m[6]);
        const f32 z = 1.0f / (m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
        return glm::mat4(
                m[0] * x, m[1] * x, m[2] * x, 0.0f,
                m[4] * y, m[5] * y, m[6] * y, 0.0f,
                m[8] * z, m[9] * z, m[10] * z, 0.0f,
                0.0f, 0.0f, 0.0f, 1.0f);
    }
    
    inline glm::mat4 modelMatrix(glm::vec3 position, glm::vec3 rotation, glm::vec3 scale)
    {
        glm::mat4 model = glm::translate(glm::mat4(1.0f), position);
        model = glm::rotate(model, glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::rotate(model, glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
        model = glm::rotate(model, glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::scale(model, scale);
    }

    inline glm::vec3 orbitPosition(glm::vec3 target, float distance, float pitch, float yaw)
    {
        const float p = glm::radians(pitch);
        const float y = glm::radians(yaw);
        const glm::vec3 offset {
            std::cos(p) * std::sin(y),
            std::sin(p),
            std::cos(p) * std::cos(y)
        };
        return target + offset * distance;
    }

    inline glm::mat4 perspectiveView(const CameraData& camera)
    {
        const glm::vec3 eye = orbitPosition(camera.target, camera.distance, camera.pitch, camera.yaw);
        return glm::lookAt(eye, camera.target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    inline glm::mat4 perspectiveProjection(float fov, float aspect, float znear, float zfar)
    {
        glm::mat4 proj = glm::perspective(glm::radians(fov), aspect, znear, zfar);
        proj[1][1] *= -1.0f;
        return proj;
    }

} //namespace Lumos::Math
