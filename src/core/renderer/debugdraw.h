#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "renderdata.h"

namespace Lumos
{
    class DebugDraw
    {
    public:
        void line(glm::vec3 a, glm::vec3 b, glm::vec3 color);
        void box(glm::vec3 min, glm::vec3 max, glm::vec3 color);
        // horizontal circle on the XZ plane
        void circle(glm::vec3 center, float radius, glm::vec3 color, int segments = 24);

        std::span<const DebugVertex> vertices();
        void clear();
    private:
        std::vector<DebugVertex> m_vertices;
    };
} //namespace Lumos
