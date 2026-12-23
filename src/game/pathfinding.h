#pragma once
#include <glm/glm.hpp>
#include <span>
#include <memory_resource>

class CollisionGrid;

// 8-directional A* over the grid's free cells, no cutting past wall corners.
// Returns the cells after start up to and including goal; empty if there is no path.
uint32_t findPath(const CollisionGrid& grid, glm::ivec2 start, glm::ivec2 goal, std::span<glm::ivec2> out, std::pmr::memory_resource* scratch, int maxexpanded = 4096);
