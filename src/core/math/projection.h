#pragma once
#include <glm/glm.hpp>
#include <glm/gtc//matrix_transform.hpp>
#include <cmath>
#include "renderer/renderdata.h"

namespace Lumos::Math
{
        inline glm::mat4 view(float rotation, glm::vec2 position)
        {
            glm::mat4 view;
            view = glm::rotate(glm::mat4(1.0f), -rotation, glm::vec3(0.0f, 0.0f, 1.0f));
            view = view * glm::translate(glm::mat4(1.0f), glm::vec3(-position, 0.0f));
            return view;
        }

        inline glm::mat4 orthoProjection(glm::vec2 size, float zoom)
        {
            const glm::vec2 halfsize = size / (2.0f * zoom);
            return glm::ortho(
                    -halfsize.x,
                    halfsize.x,
                    -halfsize.y,
                    halfsize.y,
                    -1.0f,
                     1.0f);
        }

        inline glm::mat4 orthoViewProj(const CameraData& camera)
        {
            return orthoProjection(camera.size, camera.zoom) * view(camera.rotation, camera.position);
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
