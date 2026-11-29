#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

/*
 * Solid/empty cells on the XZ plane. Cell (x, z) covers [x - 0.5, x + 0.5] x [z - 0.5, z + 0.5].
 * Cells outside the grid count as solid.
 */
class CollisionGrid
{
public:
    CollisionGrid(glm::ivec2 mincell, glm::ivec2 size);

    void setSolid(glm::ivec2 cell, bool solid);
    bool isSolid(glm::ivec2 cell) const;
    glm::ivec2 cellAt(glm::vec3 position) const;

    glm::vec3 moveAndSlide(glm::vec3 position, float radius, glm::vec3 delta) const;
    bool overlaps(glm::vec3 position, float radius) const;

    glm::ivec2 minCell() const;
    glm::ivec2 size() const;

private:
    glm::vec3 pushOut(glm::vec3 position, float radius) const;
    bool contains(glm::ivec2 cell) const;
    size_t index(glm::ivec2 cell) const;

    glm::ivec2 m_mincell;
    glm::ivec2 m_size;
    std::vector<uint8_t> m_solid;
};
