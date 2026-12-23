#pragma once
#include <glm/glm.hpp>
#include <array>

struct PlayerController
{
    float maxspeed = 6.0f;
    float acceleration = 45.0f;
    float deceleration = 60.0f;
    glm::vec3 velocity{0.0f};
    glm::vec3 knockback{0.0f};
    glm::vec3 aimdirection{0.0f, 0.0f, 1.0f};

    float dashspeed = 16.0f;
    float dashduration = 0.15f;
    float dashcooldown = 0.6f;
    float dashtimer = 0.0f;
    float dashcooldowntimer = 0.0f;
    glm::vec3 dashdirection{0.0f};

    float firecooldown = 0.25f;
    float firetimer = 0.0f;
};

struct CircleCollider
{
    float radius = 0.3f;
};

struct CameraFollow
{
    float followspeed = 8.0f;
    float mindistance = 8.0f;
    float maxdistance = 40.0f;
    float zoomstep = 1.1f;
};

struct Health
{
    float max = 3.0f;
    float current = 3.0f;
    float invulnerabletimer = 0.0f;
    float flashtimer = 0.0f;
};

// the CubeMesh color without hit flashes or telegraphs
struct BaseColor
{
    glm::vec4 color{1.0f};
};

struct Telegraph
{
    float amount = 0.0f;
};

struct Projectile
{
    glm::vec3 velocity{0.0f};
    float lifetime = 1.5f;
    float radius = 0.15f;
    float damage = 1.0f;
    float knockback = 7.0f;
};

// marks projectiles fired by enemies: they hit the player, not other enemies
struct EnemyProjectile
{
};

struct Knockback
{
    glm::vec3 velocity{0.0f};
    float decay = 8.0f;
};

enum class AIState
{
    Idle,
    Chase,
    Windup,
    Lunge,
    Recover
};

struct AINavigator
{
    static constexpr uint32_t MAXPATH = 64;
    float speed = 3.2f;
    glm::vec3 destination{0.0f};
    bool hasdestination = false;
    std::array<glm::ivec2, MAXPATH> path{};
    uint32_t pathlength = 0;
    size_t pathindex = 0;
    float repathtimer = 0.0f;
    float repathinterval = 0.4f;
};

struct AI
{
    AIState state = AIState::Idle;
    float timer = 0.0f;
    float detectradius = 12.0f;
    float leashradius = 18.0f;
    float preferreddistance = 1.2f;
};

struct MeleeAttack
{
    float range = 1.4f;
    float windup = 0.45f;
    float lungeduration = 0.2f;
    float lungespeed = 9.0f;
    float recoverduration = 0.6f;
    float damage = 1.0f;
    float knockback = 8.0f;
    glm::vec3 direction{0.0f};
    float timer = 0.0f;
    bool hit = false;
    enum class Phase
    {
        Ready,
        Windup,
        Lunge
    } phase = Phase::Ready;
};

struct RangedAttack
{
    float range = 7.0f;
    float windup = 0.6f;
    float cooldown = 1.5f;
    float projectilespeed = 7.0f;
    float damage = 1.0f;
    float timer = 0.0f;
};
