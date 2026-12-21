#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <memory_resource>


class Ecs;
class CollisionGrid;
namespace Lumos
{
    class Input;
    class Window;
    class DebugDraw;
}

glm::vec3 mouseAimPoint(const Ecs& ecs, const Lumos::Input& input, const Lumos::Window& window, float planeheight);

void updatePlayer(Ecs& ecs, const Lumos::Input& input, const CollisionGrid& grid, glm::vec3 aimpoint, float dt,
        std::pmr::memory_resource* scratch);
void updateProjectiles(Ecs& ecs, const CollisionGrid& grid, float dt);
void updateAI(Ecs& ecs, float dt);
void updateNavigation(Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateMeleeAttacks(Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateRangedAttacks(Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateKnockback(Ecs& ecs, const CollisionGrid& grid, float dt);
void updateHealth(Ecs& ecs, float dt);
void updateVisuals(Ecs& ecs);
void updateCameraFollow(Ecs& ecs, const Lumos::Input& input, float dt);

uint32_t spawnMeleeEnemy(Ecs& ecs, glm::vec3 position);
uint32_t spawnRangedEnemy(Ecs& ecs, glm::vec3 position);
size_t enemyCount(const Ecs& ecs);

void drawHud(Ecs& ecs, glm::vec3 aimpoint, Lumos::DebugDraw& debugdraw);
void drawCollisionDebug(Ecs& ecs, const CollisionGrid& grid, Lumos::DebugDraw& debugdraw);
