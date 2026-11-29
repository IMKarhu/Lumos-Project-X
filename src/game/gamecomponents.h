#pragma once
#include <glm/glm.hpp>
#include <vector>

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

struct Projectile
{
    glm::vec3 velocity{0.0f};
    float lifetime = 1.5f;
    float radius = 0.15f;
    float damage = 1.0f;
    float knockback = 7.0f;
};

enum class EnemyState
{
    Idle,
    Chase,
    Windup,
    Lunge,
    Recover
};

struct MeleeEnemy
{
    EnemyState state = EnemyState::Idle;
    float timer = 0.0f;

    float speed = 3.2f;
    float detectradius = 12.0f;
    float attackrange = 1.4f;
    float windupduration = 0.45f;
    float lungeduration = 0.2f;
    float lungespeed = 9.0f;
    float recoverduration = 0.6f;
    float damage = 1.0f;

    glm::vec3 lungedirection{0.0f};
    bool lungehit = false;
    glm::vec3 knockback{0.0f};

    std::vector<glm::ivec2> path;
    size_t pathindex = 0;
    float repathtimer = 0.0f;
};
