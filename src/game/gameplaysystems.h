#pragma once
#include <glm/glm.hpp>
#include <cstdint>
#include <memory_resource>


class CollisionGrid;
namespace Lumos
{
    namespace World
    {
        class Ecs;
    }
    class Input;
    struct Window;
    class DebugDraw;
}

glm::vec3 mouseAimPoint(const Lumos::World::Ecs& ecs, const Lumos::Input& input, const Lumos::Window& window, float planeheight);

void updatePlayer(Lumos::World::Ecs& ecs, const Lumos::Input& input, const CollisionGrid& grid, glm::vec3 aimpoint, float dt,
        std::pmr::memory_resource* scratch);
void updateProjectiles(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt);
void updateAI(Lumos::World::Ecs& ecs, float dt);
void updateNavigation(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateMeleeAttacks(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateRangedAttacks(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch);
void updateKnockback(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt);
void updateHealth(Lumos::World::Ecs& ecs, float dt);
void updateVisuals(Lumos::World::Ecs& ecs);
void updateCameraFollow(Lumos::World::Ecs& ecs, const Lumos::Input& input, float dt);

uint32_t spawnMeleeEnemy(Lumos::World::Ecs& ecs, glm::vec3 position);
uint32_t spawnRangedEnemy(Lumos::World::Ecs& ecs, glm::vec3 position);
size_t enemyCount(const Lumos::World::Ecs& ecs);

void drawHud(Lumos::World::Ecs& ecs, glm::vec3 aimpoint, Lumos::DebugDraw& debugdraw);
void drawCollisionDebug(Lumos::World::Ecs& ecs, const CollisionGrid& grid, Lumos::DebugDraw& debugdraw);
