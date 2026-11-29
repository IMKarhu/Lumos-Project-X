#include "collisiongrid.h"
#include <algorithm>
#include <cmath>

CollisionGrid::CollisionGrid(glm::ivec2 mincell, glm::ivec2 size)
    : m_mincell(mincell)
    , m_size(size)
    , m_solid(static_cast<size_t>(size.x * size.y), 0)
{
}

void CollisionGrid::setSolid(glm::ivec2 cell, bool solid)
{
    if (contains(cell)) {
        m_solid[index(cell)] = solid ? 1 : 0;
    }
}

bool CollisionGrid::isSolid(glm::ivec2 cell) const
{
    return !contains(cell) || m_solid[index(cell)] != 0;
}

glm::ivec2 CollisionGrid::cellAt(glm::vec3 position) const
{
    return {static_cast<int>(std::floor(position.x + 0.5f)), static_cast<int>(std::floor(position.z + 0.5f))};
}

glm::vec3 CollisionGrid::moveAndSlide(glm::vec3 position, float radius, glm::vec3 delta) const
{
    // substeps keep a fast mover from skipping through a wall in one frame
    const float distance = glm::length(glm::vec2(delta.x, delta.z));
    const int steps = std::max(1, static_cast<int>(std::ceil(distance / (radius * 0.5f))));
    const glm::vec3 step = delta / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i) {
        position.x += step.x;
        position = pushOut(position, radius);
        position.z += step.z;
        position = pushOut(position, radius);
    }
    position.y += delta.y;
    return position;
}

bool CollisionGrid::overlaps(glm::vec3 position, float radius) const
{
    const glm::ivec2 min = cellAt(position - glm::vec3(radius));
    const glm::ivec2 max = cellAt(position + glm::vec3(radius));
    const glm::vec2 center{position.x, position.z};
    for (int z = min.y; z <= max.y; ++z) {
        for (int x = min.x; x <= max.x; ++x) {
            if (!isSolid({x, z})) {
                continue;
            }
            const glm::vec2 boxmin{x - 0.5f, z - 0.5f};
            const glm::vec2 closest = glm::clamp(center, boxmin, boxmin + 1.0f);
            const glm::vec2 d = center - closest;
            constexpr float touchtolerance = 1e-4f;
            const float inner = radius - touchtolerance;
            if (glm::dot(d, d) < inner * inner) {
                return true;
            }
        }
    }
    return false;
}

glm::ivec2 CollisionGrid::minCell() const
{
    return m_mincell;
}

glm::ivec2 CollisionGrid::size() const
{
    return m_size;
}

glm::vec3 CollisionGrid::pushOut(glm::vec3 position, float radius) const
{
    const glm::ivec2 min = cellAt(position - glm::vec3(radius + 1.0f));
    const glm::ivec2 max = cellAt(position + glm::vec3(radius + 1.0f));

    for (int z = min.y; z <= max.y; ++z) {
        for (int x = min.x; x <= max.x; ++x) {
            if (!isSolid({x, z})) {
                continue;
            }
            const glm::vec2 center{position.x, position.z};
            const glm::vec2 boxmin{x - 0.5f, z - 0.5f};
            const glm::vec2 boxmax = boxmin + 1.0f;
            const glm::vec2 closest = glm::clamp(center, boxmin, boxmax);
            const glm::vec2 d = center - closest;
            const float distancesq = glm::dot(d, d);
            if (distancesq >= radius * radius) {
                continue;
            }

            glm::vec2 resolved = center;
            if (distancesq > 1e-8f) {
                const float dist = std::sqrt(distancesq);
                resolved += d / dist * (radius - dist);
            } else {
                // center is inside the box: leave through the nearest face
                const float left = center.x - boxmin.x;
                const float right = boxmax.x - center.x;
                const float back = center.y - boxmin.y;
                const float front = boxmax.y - center.y;
                const float nearest = std::min({left, right, back, front});
                if (nearest == left) resolved.x = boxmin.x - radius;
                else if (nearest == right) resolved.x = boxmax.x + radius;
                else if (nearest == back) resolved.y = boxmin.y - radius;
                else resolved.y = boxmax.y + radius;
            }
            position.x = resolved.x;
            position.z = resolved.y;
        }
    }
    return position;
}

bool CollisionGrid::contains(glm::ivec2 cell) const
{
    const glm::ivec2 local = cell - m_mincell;
    return local.x >= 0 && local.y >= 0 && local.x < m_size.x && local.y < m_size.y;
}

size_t CollisionGrid::index(glm::ivec2 cell) const
{
    const glm::ivec2 local = cell - m_mincell;
    return static_cast<size_t>(local.y * m_size.x + local.x);
}
