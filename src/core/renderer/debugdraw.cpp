#include "debugdraw.h"
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace Lumos
{
    void DebugDraw::line(glm::vec3 a, glm::vec3 b, glm::vec3 color)
    {
        m_vertices.push_back({a, color});
        m_vertices.push_back({b, color});
    }

    void DebugDraw::box(glm::vec3 min, glm::vec3 max, glm::vec3 color)
    {
        const glm::vec3 c[8] = {
            {min.x, min.y, min.z}, {max.x, min.y, min.z}, {max.x, min.y, max.z}, {min.x, min.y, max.z},
            {min.x, max.y, min.z}, {max.x, max.y, min.z}, {max.x, max.y, max.z}, {min.x, max.y, max.z}
        };
        for (int i = 0; i < 4; ++i) {
            line(c[i], c[(i + 1) % 4], color);
            line(c[i + 4], c[(i + 1) % 4 + 4], color);
            line(c[i], c[i + 4], color);
        }
    }

    void DebugDraw::circle(glm::vec3 center, float radius, glm::vec3 color, int segments)
    {
        const float step = glm::two_pi<float>() / static_cast<float>(segments);
        for (int i = 0; i < segments; ++i) {
            const float a0 = step * static_cast<float>(i);
            const float a1 = step * static_cast<float>(i + 1);
            line(center + glm::vec3(std::cos(a0), 0.0f, std::sin(a0)) * radius,
                 center + glm::vec3(std::cos(a1), 0.0f, std::sin(a1)) * radius,
                 color);
        }
    }

    std::vector<DebugVertex> DebugDraw::takeVertices()
    {
        std::vector<DebugVertex> vertices = std::move(m_vertices);
        m_vertices.clear();
        return vertices;
    }
} //namespace Lumos
