#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <memory_resource>

class CollisionGrid;

// 8-directional A* over the grid's free cells, no cutting past wall corners.
// Returns the cells after start up to and including goal; empty if there is no path.
std::vector<glm::ivec2> findPath(const CollisionGrid& grid, glm::ivec2 start, glm::ivec2 goal, std::pmr::memory_resource* scratch, int maxexpanded = 4096);
