#include "gameplaysystems.h"
#include "gamecomponents.h"
#include "collisiongrid.h"
#include "pathfinding.h"
#include "ecs/ecs.h"
#include "math/projection.h"
#include "renderer/debugdraw.h"
#include "windowing/input.h"
#include "windowing/window.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    constexpr float bolt_height = 0.6f;

    glm::vec3 moveTowards(glm::vec3 current, glm::vec3 target, float maxstep)
    {
        const glm::vec3 delta = target - current;
        const float length = glm::length(delta);
        if (length <= maxstep || length == 0.0f) {
            return target;
        }
        return current + delta / length * maxstep;
    }

    glm::vec3 flat(glm::vec3 v)
    {
        return {v.x, 0.0f, v.z};
    }

    glm::vec3 safeNormalize(glm::vec3 v, glm::vec3 fallback)
    {
        const float length = glm::length(v);
        return length > 1e-5f ? v / length : fallback;
    }

    float radiusOf(const Ecs& ecs, Entity ent, float fallback)
    {
        return ecs.hasComponent<CircleCollider>(ent) ? ecs.getComponent<CircleCollider>(ent).radius : fallback;
    }

    float cameraYaw(const Ecs& ecs)
    {
        for (auto ent : ecs.view<Lumos::Camera>()) {
            return ecs.getComponent<Lumos::Camera>(ent).yaw;
        }
        return 0.0f;
    }

    bool findPlayer(const Ecs& ecs, Entity& player)
    {
        for (auto ent : ecs.view<PlayerController, Lumos::Transform3D>()) {
            player = ent;
            return true;
        }
        return false;
    }

    bool isInvulnerable(const Ecs& ecs, Entity ent)
    {
        if (ecs.hasComponent<PlayerController>(ent) && ecs.getComponent<PlayerController>(ent).dashtimer > 0.0f) {
            return true;
        }
        return ecs.hasComponent<Health>(ent) && ecs.getComponent<Health>(ent).invulnerabletimer > 0.0f;
    }

    void spawnBolt(Ecs& ecs, glm::vec3 position, glm::vec3 direction)
    {
        auto bolt = ecs.createEntity("firebolt");
        Lumos::Transform3D transform;
        transform.position = position;
        transform.scale = glm::vec3(0.25f);
        transform.rotation.y = glm::degrees(std::atan2(direction.x, direction.z));
        ecs.addComponent(bolt, transform);
        ecs.addComponent(bolt, Lumos::CubeMesh{{1.0f, 0.55f, 0.15f, 1.0f}, 1.0f});
        Projectile projectile;
        projectile.velocity = direction * 14.0f;
        ecs.addComponent(bolt, projectile);
    }

    void damage(Ecs& ecs, Entity target, float amount, glm::vec3 knockback)
    {
        if (!ecs.hasComponent<Health>(target) || isInvulnerable(ecs, target)) {
            return;
        }
        auto& health = ecs.getComponent<Health>(target);
        health.current -= amount;
        health.flashtimer = 0.12f;
        if (ecs.hasComponent<PlayerController>(target)) {
            health.invulnerabletimer = 0.8f;
            ecs.getComponent<PlayerController>(target).knockback += knockback;
        }
        if (ecs.hasComponent<MeleeEnemy>(target)) {
            ecs.getComponent<MeleeEnemy>(target).knockback += knockback;
        }
    }
}

glm::vec3 mouseAimPoint(const Ecs& ecs, const Lumos::Input& input, const Lumos::Window& window, float planeheight)
{
    Lumos::CameraData cameradata;
    bool hascamera = false;
    for (auto ent : ecs.view<Lumos::Camera>()) {
        const auto& camera = ecs.getComponent<Lumos::Camera>(ent);
        cameradata.target = camera.target;
        cameradata.distance = camera.distance;
        cameradata.pitch = camera.pitch;
        cameradata.yaw = camera.yaw;
        cameradata.fov = camera.fov;
        cameradata.znear = camera.znear;
        cameradata.zfar = camera.zfar;
        hascamera = true;
        break;
    }
    int width = 0;
    int height = 0;
    window.windowSize(width, height);
    if (!hascamera || width <= 0 || height <= 0) {
        return {0.0f, planeheight, 0.0f};
    }

    // same aspect the renderer uses (framebuffer size); it matches the window size unless DPI scaling differs
    const float aspect = static_cast<float>(window.width()) / static_cast<float>(std::max(window.height(), 1));
    const glm::mat4 viewproj = Lumos::Math::perspectiveProjection(cameradata.fov, aspect, cameradata.znear, cameradata.zfar)
                             * Lumos::Math::perspectiveView(cameradata);
    const glm::mat4 inverse = glm::inverse(viewproj);

    // Vulkan NDC: y points down like screen coordinates, depth 0..1
    const glm::vec2 mouse = input.mousePosition();
    const glm::vec2 ndc{2.0f * mouse.x / width - 1.0f, 2.0f * mouse.y / height - 1.0f};
    glm::vec4 nearpoint = inverse * glm::vec4(ndc, 0.0f, 1.0f);
    glm::vec4 farpoint = inverse * glm::vec4(ndc, 1.0f, 1.0f);
    nearpoint /= nearpoint.w;
    farpoint /= farpoint.w;

    const glm::vec3 origin{nearpoint};
    const glm::vec3 direction = glm::vec3(farpoint) - origin;
    if (std::abs(direction.y) < 1e-6f) {
        return {origin.x, planeheight, origin.z};
    }
    const float t = (planeheight - origin.y) / direction.y;
    return origin + direction * t;
}

void updatePlayer(Ecs& ecs, const Lumos::Input& input, const CollisionGrid& grid, glm::vec3 aimpoint, float dt)
{
    // the camera sits at +offset from its target, so "up the screen" points the opposite way
    const float yaw = glm::radians(cameraYaw(ecs));
    const glm::vec3 forward{-std::sin(yaw), 0.0f, -std::cos(yaw)};
    const glm::vec3 right{std::cos(yaw), 0.0f, -std::sin(yaw)};

    glm::vec3 wish{0.0f};
    if (input.keyDown(GLFW_KEY_W)) wish += forward;
    if (input.keyDown(GLFW_KEY_S)) wish -= forward;
    if (input.keyDown(GLFW_KEY_D)) wish += right;
    if (input.keyDown(GLFW_KEY_A)) wish -= right;
    const bool moving = glm::length(wish) > 0.0f;
    if (moving) {
        wish = glm::normalize(wish);
    }
    const bool dashpressed = input.keyPressed(GLFW_KEY_SPACE) || input.keyPressed(GLFW_KEY_LEFT_SHIFT);
    const bool firing = input.mouseDown(GLFW_MOUSE_BUTTON_LEFT);

    struct BoltSpawn { glm::vec3 position; glm::vec3 direction; };
    std::vector<BoltSpawn> spawns;

    for (auto ent : ecs.view<PlayerController, Lumos::Transform3D>()) {
        auto& player = ecs.getComponent<PlayerController>(ent);
        auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);
        const float radius = radiusOf(ecs, ent, 0.3f);

        player.aimdirection = safeNormalize(flat(aimpoint - transform.position), player.aimdirection);
        transform.rotation.y = glm::degrees(std::atan2(player.aimdirection.x, player.aimdirection.z));

        player.dashcooldowntimer = std::max(0.0f, player.dashcooldowntimer - dt);
        player.firetimer = std::max(0.0f, player.firetimer - dt);

        if (dashpressed && player.dashtimer <= 0.0f && player.dashcooldowntimer <= 0.0f) {
            player.dashdirection = moving ? wish : player.aimdirection;
            player.dashtimer = player.dashduration;
            player.dashcooldowntimer = player.dashcooldown;
        }

        if (player.dashtimer > 0.0f) {
            player.dashtimer -= dt;
            player.velocity = player.dashdirection * player.dashspeed;
            if (player.dashtimer <= 0.0f) {
                player.velocity = player.dashdirection * player.maxspeed;
            }
        } else {
            const float rate = moving ? player.acceleration : player.deceleration;
            player.velocity = moveTowards(player.velocity, wish * player.maxspeed, rate * dt);
        }

        const glm::vec3 previous = transform.position;
        transform.position = grid.moveAndSlide(transform.position, radius, (player.velocity + player.knockback) * dt);
        if (dt > 0.0f && player.dashtimer <= 0.0f) {
            // drop the velocity a wall absorbed, so it doesn't build up while pushing into it
            const glm::vec3 actual = (transform.position - previous) / dt - player.knockback;
            if (glm::length(actual) < glm::length(player.velocity)) {
                player.velocity = actual;
            }
        }
        player.knockback *= std::exp(-10.0f * dt);

        if (firing && player.firetimer <= 0.0f) {
            player.firetimer = player.firecooldown;
            const glm::vec3 start = transform.position + player.aimdirection * (radius + 0.2f);
            spawns.push_back({{start.x, bolt_height, start.z}, player.aimdirection});
        }
    }

    // spawned after the loop: adding components can reallocate the pools the loop references
    for (const auto& spawn : spawns) {
        if (!grid.overlaps(spawn.position, 0.15f)) {
            spawnBolt(ecs, spawn.position, spawn.direction);
        }
    }
}

void updateProjectiles(Ecs& ecs, const CollisionGrid& grid, float dt)
{
    for (auto ent : ecs.view<Projectile, Lumos::Transform3D>()) {
        auto& projectile = ecs.getComponent<Projectile>(ent);
        auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);

        projectile.lifetime -= dt;
        transform.position += projectile.velocity * dt;
        if (projectile.lifetime <= 0.0f || grid.overlaps(transform.position, projectile.radius)) {
            ecs.queueDestroy(ent);
            continue;
        }

        for (auto target : ecs.view<MeleeEnemy, Lumos::Transform3D>()) {
            const auto& targettransform = ecs.getComponent<Lumos::Transform3D>(target);
            const float reach = projectile.radius + radiusOf(ecs, target, 0.35f);
            const glm::vec3 offset = flat(targettransform.position - transform.position);
            if (glm::dot(offset, offset) < reach * reach) {
                const glm::vec3 push = safeNormalize(flat(projectile.velocity), {0.0f, 0.0f, 1.0f}) * projectile.knockback;
                damage(ecs, target, projectile.damage, push);
                ecs.queueDestroy(ent);
                break;
            }
        }
    }
}

void updateEnemies(Ecs& ecs, const CollisionGrid& grid, float dt)
{
    Entity player = 0;
    const bool hasplayer = findPlayer(ecs, player);
    const glm::vec3 playerposition = hasplayer ? ecs.getComponent<Lumos::Transform3D>(player).position : glm::vec3(0.0f);
    const float playerradius = hasplayer ? radiusOf(ecs, player, 0.3f) : 0.0f;

    struct Hit { glm::vec3 knockback; float amount; };
    std::vector<Hit> hits;

    for (auto ent : ecs.view<MeleeEnemy, Lumos::Transform3D>()) {
        auto& enemy = ecs.getComponent<MeleeEnemy>(ent);
        auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);
        const float radius = radiusOf(ecs, ent, 0.35f);

        const glm::vec3 toplayer = flat(playerposition - transform.position);
        const float distance = glm::length(toplayer);
        glm::vec3 velocity{0.0f};
        enemy.timer -= dt;

        switch (enemy.state) {
        case EnemyState::Idle:
            if (hasplayer && distance < enemy.detectradius) {
                enemy.state = EnemyState::Chase;
                enemy.repathtimer = 0.0f;
            }
            break;

        case EnemyState::Chase: {
            if (!hasplayer || distance > enemy.detectradius * 1.5f) {
                enemy.state = EnemyState::Idle;
                break;
            }
            if (distance < enemy.attackrange) {
                enemy.state = EnemyState::Windup;
                enemy.timer = enemy.windupduration;
                break;
            }
            enemy.repathtimer -= dt;
            if (enemy.repathtimer <= 0.0f) {
                enemy.repathtimer = 0.4f;
                enemy.path = findPath(grid, grid.cellAt(transform.position), grid.cellAt(playerposition));
                enemy.pathindex = 0;
            }
            glm::vec3 target = playerposition;
            while (enemy.pathindex < enemy.path.size()) {
                const glm::ivec2 cell = enemy.path[enemy.pathindex];
                const glm::vec3 waypoint{static_cast<float>(cell.x), transform.position.y, static_cast<float>(cell.y)};
                if (glm::length(flat(waypoint - transform.position)) < 0.2f) {
                    ++enemy.pathindex;
                    continue;
                }
                // the last cell is the player's own cell: head for the player directly
                if (enemy.pathindex + 1 < enemy.path.size()) {
                    target = waypoint;
                }
                break;
            }
            velocity = safeNormalize(flat(target - transform.position), {0.0f, 0.0f, 0.0f}) * enemy.speed;
            break;
        }

        case EnemyState::Windup:
            enemy.lungedirection = safeNormalize(toplayer, enemy.lungedirection);
            if (enemy.timer <= 0.0f) {
                enemy.state = EnemyState::Lunge;
                enemy.timer = enemy.lungeduration;
                enemy.lungehit = false;
            }
            break;

        case EnemyState::Lunge:
            velocity = enemy.lungedirection * enemy.lungespeed;
            if (hasplayer && !enemy.lungehit && distance < radius + playerradius + 0.1f) {
                enemy.lungehit = true;
                hits.push_back({enemy.lungedirection * 8.0f, enemy.damage});
            }
            if (enemy.timer <= 0.0f) {
                enemy.state = EnemyState::Recover;
                enemy.timer = enemy.recoverduration;
            }
            break;

        case EnemyState::Recover:
            if (enemy.timer <= 0.0f) {
                enemy.state = EnemyState::Chase;
                enemy.repathtimer = 0.0f;
            }
            break;
        }

        if (glm::length(toplayer) > 1e-4f && enemy.state != EnemyState::Lunge) {
            transform.rotation.y = glm::degrees(std::atan2(toplayer.x, toplayer.z));
        }
        transform.position = grid.moveAndSlide(transform.position, radius, (velocity + enemy.knockback) * dt);
        enemy.knockback *= std::exp(-8.0f * dt);
    }

    for (const auto& hit : hits) {
        damage(ecs, player, hit.amount, hit.knockback);
    }
}

void updateHealth(Ecs& ecs, float dt)
{
    for (auto ent : ecs.view<Health>()) {
        auto& health = ecs.getComponent<Health>(ent);
        health.invulnerabletimer = std::max(0.0f, health.invulnerabletimer - dt);
        health.flashtimer = std::max(0.0f, health.flashtimer - dt);
        if (health.current > 0.0f) {
            continue;
        }

        if (ecs.hasComponent<PlayerController>(ent)) {
            // test respawn until there's a real death and home base
            auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);
            auto& player = ecs.getComponent<PlayerController>(ent);
            transform.position = {0.0f, 0.6f, 0.0f};
            player.velocity = glm::vec3(0.0f);
            player.knockback = glm::vec3(0.0f);
            health.current = health.max;
            health.invulnerabletimer = 1.5f;
        } else {
            ecs.queueDestroy(ent);
        }
    }
}

void updateVisuals(Ecs& ecs)
{
    const glm::vec4 white{1.0f};
    const glm::vec4 telegraph{1.0f, 0.85f, 0.5f, 1.0f};

    for (auto ent : ecs.view<BaseColor, Lumos::CubeMesh>()) {
        const auto& base = ecs.getComponent<BaseColor>(ent);
        auto& mesh = ecs.getComponent<Lumos::CubeMesh>(ent);
        mesh.color = base.color;
        mesh.emissive = 0.0f;

        if (ecs.hasComponent<MeleeEnemy>(ent)) {
            const auto& enemy = ecs.getComponent<MeleeEnemy>(ent);
            if (enemy.state == EnemyState::Windup) {
                const float t = 1.0f - std::clamp(enemy.timer / enemy.windupduration, 0.0f, 1.0f);
                mesh.color = glm::mix(base.color, telegraph, t);
                mesh.emissive = t;
            } else if (enemy.state == EnemyState::Lunge) {
                mesh.color = telegraph;
                mesh.emissive = 1.0f;
            }
        }
        if (ecs.hasComponent<PlayerController>(ent) && ecs.getComponent<PlayerController>(ent).dashtimer > 0.0f) {
            mesh.emissive = 0.6f;
        }
        if (ecs.hasComponent<Health>(ent) && ecs.getComponent<Health>(ent).flashtimer > 0.0f) {
            mesh.color = white;
            mesh.emissive = 1.0f;
        }
    }
}

void updateCameraFollow(Ecs& ecs, const Lumos::Input& input, float dt)
{
    Entity player = 0;
    const bool hasplayer = findPlayer(ecs, player);
    const glm::vec3 playerposition = hasplayer ? ecs.getComponent<Lumos::Transform3D>(player).position : glm::vec3(0.0f);

    for (auto ent : ecs.view<CameraFollow, Lumos::Camera>()) {
        const auto& follow = ecs.getComponent<CameraFollow>(ent);
        auto& camera = ecs.getComponent<Lumos::Camera>(ent);

        if (hasplayer) {
            // frame-rate independent smoothing
            const float blend = 1.0f - std::exp(-follow.followspeed * dt);
            camera.target += (playerposition - camera.target) * blend;
        }

        const float scroll = input.scrollDelta();
        if (scroll != 0.0f) {
            camera.distance *= std::pow(follow.zoomstep, -scroll);
            camera.distance = std::clamp(camera.distance, follow.mindistance, follow.maxdistance);
        }
    }
}

uint32_t spawnMeleeEnemy(Ecs& ecs, glm::vec3 position)
{
    const glm::vec4 color{0.65f, 0.15f, 0.15f, 1.0f};
    auto enemy = ecs.createEntity("meleeenemy");
    Lumos::Transform3D transform;
    transform.position = position;
    transform.scale = {0.7f, 0.9f, 0.7f};
    ecs.addComponent(enemy, transform);
    ecs.addComponent(enemy, Lumos::CubeMesh{color});
    ecs.addComponent(enemy, BaseColor{color});
    ecs.addComponent(enemy, CircleCollider{0.35f});
    ecs.addComponent(enemy, Health{});
    ecs.addComponent(enemy, MeleeEnemy{});
    return enemy;
}

size_t enemyCount(const Ecs& ecs)
{
    size_t count = 0;
    for ([[maybe_unused]] auto ent : ecs.view<MeleeEnemy>()) {
        ++count;
    }
    return count;
}

void drawHud(Ecs& ecs, glm::vec3 aimpoint, Lumos::DebugDraw& debugdraw)
{
    debugdraw.circle({aimpoint.x, 0.02f, aimpoint.z}, 0.25f, {1.0f, 0.7f, 0.3f}, 16);

    // health pips above heads, three stacked lines so they read thicker
    for (auto ent : ecs.view<Health, Lumos::Transform3D>()) {
        const auto& health = ecs.getComponent<Health>(ent);
        const auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);
        const bool isplayer = ecs.hasComponent<PlayerController>(ent);
        const glm::vec3 full = isplayer ? glm::vec3(0.3f, 1.0f, 0.4f) : glm::vec3(1.0f, 0.3f, 0.25f);
        const glm::vec3 empty{0.25f, 0.25f, 0.25f};

        const int pips = static_cast<int>(health.max);
        const float pipwidth = 0.18f;
        const float gap = 0.05f;
        const float total = pips * pipwidth + (pips - 1) * gap;
        const glm::vec3 top = transform.position + glm::vec3(0.0f, transform.scale.y * 0.5f + 0.35f, 0.0f);
        for (int i = 0; i < pips; ++i) {
            const glm::vec3 color = static_cast<float>(i) < health.current ? full : empty;
            const float x0 = -total * 0.5f + i * (pipwidth + gap);
            for (int line = 0; line < 3; ++line) {
                const glm::vec3 offset{0.0f, line * 0.02f, 0.0f};
                debugdraw.line(top + offset + glm::vec3(x0, 0.0f, 0.0f),
                               top + offset + glm::vec3(x0 + pipwidth, 0.0f, 0.0f), color);
            }
        }
    }
}

void drawCollisionDebug(Ecs& ecs, const CollisionGrid& grid, Lumos::DebugDraw& debugdraw)
{
    const glm::vec3 wallcolor{1.0f, 0.35f, 0.3f};
    const glm::vec3 collidercolor{0.3f, 1.0f, 0.4f};
    const glm::vec3 pathcolor{1.0f, 0.9f, 0.2f};
    const glm::ivec2 min = grid.minCell();
    const glm::ivec2 max = min + grid.size();
    for (int z = min.y; z < max.y; ++z) {
        for (int x = min.x; x < max.x; ++x) {
            if (grid.isSolid({x, z})) {
                debugdraw.box({x - 0.5f, 0.0f, z - 0.5f}, {x + 0.5f, 2.02f, z + 0.5f}, wallcolor);
            }
        }
    }
    for (auto ent : ecs.view<CircleCollider, Lumos::Transform3D>()) {
        const auto& collider = ecs.getComponent<CircleCollider>(ent);
        const auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);
        debugdraw.circle({transform.position.x, 0.02f, transform.position.z}, collider.radius, collidercolor);
    }
    for (auto ent : ecs.view<MeleeEnemy, Lumos::Transform3D>()) {
        const auto& enemy = ecs.getComponent<MeleeEnemy>(ent);
        glm::vec3 previous = ecs.getComponent<Lumos::Transform3D>(ent).position;
        previous.y = 0.05f;
        for (size_t i = enemy.pathindex; i < enemy.path.size(); ++i) {
            const glm::vec3 point{static_cast<float>(enemy.path[i].x), 0.05f, static_cast<float>(enemy.path[i].y)};
            debugdraw.line(previous, point, pathcolor);
            previous = point;
        }
    }
}
