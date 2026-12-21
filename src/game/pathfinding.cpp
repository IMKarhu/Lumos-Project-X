#include "pathfinding.h"
#include "collisiongrid.h"
#include <queue>
#include <limits>
#include <cmath>
#include <algorithm>

namespace
{
    float octile(glm::ivec2 a, glm::ivec2 b)
    {
        const int dx = std::abs(a.x - b.x);
        const int dy = std::abs(a.y - b.y);
        return static_cast<float>(std::max(dx, dy)) + (std::sqrt(2.0f) - 1.0f) * static_cast<float>(std::min(dx, dy));
    }
}

std::vector<glm::ivec2> findPath(const CollisionGrid& grid, glm::ivec2 start, glm::ivec2 goal, std::pmr::memory_resource* scratch, int maxexpanded)
{
    if (grid.isSolid(start) || grid.isSolid(goal)) {
        return {};
    }
    if (start == goal) {
        return {goal};
    }

    const glm::ivec2 mincell = grid.minCell();
    const glm::ivec2 size = grid.size();
    const auto toindex = [&](glm::ivec2 c) { return (c.y - mincell.y) * size.x + (c.x - mincell.x); };
    const auto tocell = [&](int i) { return glm::ivec2(i % size.x + mincell.x, i / size.x + mincell.y); };

    const int count = size.x * size.y;
    std::vector<float> gscore(count, std::numeric_limits<float>::max());
    std::vector<int> parent(count, -1);
    std::vector<bool> closed(count, false);

    using Node = std::pair<float, int>;
    std::pmr::vector<Node> storage{scratch};
    storage.reserve(64);
    std::priority_queue<Node, std::pmr::vector<Node>, std::greater<Node>> open{std::greater<Node>{}, std::move(storage)};

    const int startindex = toindex(start);
    const int goalindex = toindex(goal);
    gscore[startindex] = 0.0f;
    open.push({octile(start, goal), startindex});

    constexpr glm::ivec2 directions[8] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };
    int expanded = 0;

    while (!open.empty() && expanded < maxexpanded) {
        const int current = open.top().second;
        open.pop();
        if (closed[current]) {
            continue;
        }
        closed[current] = true;
        ++expanded;

        if (current == goalindex) {
            std::vector<glm::ivec2> path;
            for (int i = goalindex; i != startindex; i = parent[i]) {
                path.push_back(tocell(i));
            }
            std::reverse(path.begin(), path.end());
            return path;
        }

        const glm::ivec2 cell = tocell(current);
        for (const glm::ivec2 dir : directions) {
            const glm::ivec2 next = cell + dir;
            if (grid.isSolid(next)) {
                continue;
            }
            const bool diagonal = dir.x != 0 && dir.y != 0;
            if (diagonal && (grid.isSolid({cell.x + dir.x, cell.y}) || grid.isSolid({cell.x, cell.y + dir.y}))) {
                continue;
            }
            const int nextindex = toindex(next);
            const float tentative = gscore[current] + (diagonal ? std::sqrt(2.0f) : 1.0f);
            if (tentative < gscore[nextindex]) {
                gscore[nextindex] = tentative;
                parent[nextindex] = current;
                open.push({tentative + octile(next, goal), nextindex});
            }
        }
    }
    return {};
}
