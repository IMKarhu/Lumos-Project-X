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

    float radiusOf(const Lumos::World::Ecs& ecs, Entity ent, float fallback)
    {
        return ecs.hasComponent<CircleCollider>(ent) ? ecs.getComponent<CircleCollider>(ent).radius : fallback;
    }

    float cameraYaw(const Lumos::World::Ecs& ecs)
    {
        for (auto ent : ecs.view<Lumos::Camera>()) {
            return ecs.getComponent<Lumos::Camera>(ent).yaw;
        }
        return 0.0f;
    }

    bool findPlayer(const Lumos::World::Ecs& ecs, Entity& player)
    {
        for (auto ent : ecs.view<PlayerController, Lumos::Transform>()) {
            player = ent;
            return true;
        }
        return false;
    }

    bool isInvulnerable(const Lumos::World::Ecs& ecs, Entity ent)
    {
        if (ecs.hasComponent<PlayerController>(ent) && ecs.getComponent<PlayerController>(ent).dashtimer > 0.0f) {
            return true;
        }
        return ecs.hasComponent<Health>(ent) && ecs.getComponent<Health>(ent).invulnerabletimer > 0.0f;
    }

    struct BoltSpawn
    {
        glm::vec3 position;
        glm::vec3 direction;
        float speed;
        float damage;
        bool hostile;
    };

    void spawnBolt(Lumos::World::Ecs& ecs, const BoltSpawn& spawn)
    {
        auto bolt = ecs.createEntity(spawn.hostile ? "enemybolt" : "firebolt");
        Lumos::Transform transform;
        transform.position = spawn.position;
        transform.scale = glm::vec3(0.25f);
        transform.rotation.y = glm::degrees(std::atan2(spawn.direction.x, spawn.direction.z));
        ecs.addComponent(bolt, transform);
        const glm::vec4 color = spawn.hostile ? glm::vec4{0.6f, 0.3f, 1.0f, 1.0f} : glm::vec4{1.0f, 0.55f, 0.15f, 1.0f};
        ecs.addComponent(bolt, Lumos::CubeMesh{color, 1.0f});
        Projectile projectile;
        projectile.velocity = spawn.direction * spawn.speed;
        projectile.damage = spawn.damage;
        ecs.addComponent(bolt, projectile);
        if (spawn.hostile) {
            ecs.addComponent(bolt, EnemyProjectile{});
        }
    }

    void damage(Lumos::World::Ecs& ecs, Entity target, float amount, glm::vec3 knockback)
    {
        if (!ecs.hasComponent<Health>(target) || isInvulnerable(ecs, target)) {
            return;
        }
        auto& health = ecs.getComponent<Health>(target);
        health.current -= amount;
        health.flashtimer = 0.12f;
        if (ecs.hasComponent<PlayerController>(target)) {
            health.invulnerabletimer = 0.8f;
        }
        if (ecs.hasComponent<Knockback>(target)) {
            ecs.getComponent<Knockback>(target).velocity += knockback;
        }
    }

    void setTelegraph(Lumos::World::Ecs& ecs, Entity ent, float amount)
    {
        if (ecs.hasComponent<Telegraph>(ent)) {
            ecs.getComponent<Telegraph>(ent).amount = amount;
        }
    }

    struct PlayerInfo
    {
        bool exists = false;
        Entity entity = 0;
        glm::vec3 position{0.0f};
        float radius = 0.3f;
    };

    PlayerInfo playerInfo(const Lumos::World::Ecs& ecs)
    {
        PlayerInfo info;
        info.exists = findPlayer(ecs, info.entity);
        if (info.exists) {
            info.position = ecs.getComponent<Lumos::Transform>(info.entity).position;
            info.radius = radiusOf(ecs, info.entity, 0.3f);
        }
        return info;
    }
}

glm::vec3 mouseAimPoint(const Lumos::World::Ecs& ecs, const Lumos::Input& input, const Lumos::Window& window, float planeheight)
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

void updatePlayer(Lumos::World::Ecs& ecs, const Lumos::Input& input, const CollisionGrid& grid, glm::vec3 aimpoint, float dt,
        std::pmr::memory_resource* scratch)
{
    std::pmr::vector<BoltSpawn> spawns{scratch};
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


    for (auto [ent, player, transform] : ecs.each<PlayerController, Lumos::Transform>()) {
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
        transform.position = grid.moveAndSlide(transform.position, radius, player.velocity * dt);
        if (dt > 0.0f && player.dashtimer <= 0.0f) {
            // drop the velocity a wall absorbed, so it doesn't build up while pushing into it
            const glm::vec3 actual = (transform.position - previous) / dt;
            if (glm::length(actual) < glm::length(player.velocity)) {
                player.velocity = actual;
            }
        }

        if (firing && player.firetimer <= 0.0f) {
            player.firetimer = player.firecooldown;
            const glm::vec3 start = transform.position + player.aimdirection * (radius + 0.2f);
            spawns.push_back({{start.x, bolt_height, start.z}, player.aimdirection, 14.0f, 1.0f, false});
        }
    }

    // spawned after the loop: adding components can reallocate the pools the loop references
    for (const auto& spawn : spawns) {
        if (!grid.overlaps(spawn.position, 0.15f)) {
            spawnBolt(ecs, spawn);
        }
    }
}

void updateProjectiles(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt)
{
    const PlayerInfo player = playerInfo(ecs);

    for (auto [ent, projectile, transform] : ecs.each<Projectile, Lumos::Transform>()) {
        projectile.lifetime -= dt;
        transform.position += projectile.velocity * dt;
        if (projectile.lifetime <= 0.0f || grid.overlaps(transform.position, projectile.radius)) {
            ecs.queueDestroy(ent);
            continue;
        }

        const glm::vec3 push = safeNormalize(flat(projectile.velocity), {0.0f, 0.0f, 1.0f}) * projectile.knockback;

        if (ecs.hasComponent<EnemyProjectile>(ent)) {
            if (!player.exists) {
                continue;
            }
            const float reach = projectile.radius + player.radius;
            const glm::vec3 offset = flat(player.position - transform.position);
            if (glm::dot(offset, offset) < reach * reach) {
                damage(ecs, player.entity, projectile.damage, push);
                ecs.queueDestroy(ent);
            }
            continue;
        }

        for (auto [target, ai, targettransform] : ecs.each<AI, Lumos::Transform>()) {
            const float reach = projectile.radius + radiusOf(ecs, target, 0.35f);
            const glm::vec3 offset = flat(targettransform.position - transform.position);
            if (glm::dot(offset, offset) < reach * reach) {
                damage(ecs, target, projectile.damage, push);
                ecs.queueDestroy(ent);
                break;
            }
        }
    }
}

void updateAI(Lumos::World::Ecs& ecs, float dt)
{
    const PlayerInfo player = playerInfo(ecs);

    for (auto [ent, ai, transform] : ecs.each<AI, Lumos::Transform>()) {
        const glm::vec3 toplayer = flat(player.position - transform.position);
        const float distance = glm::length(toplayer);
        AINavigator* navigator = ecs.hasComponent<AINavigator>(ent) ? &ecs.getComponent<AINavigator>(ent) : nullptr;

        switch (ai.state) {
        case AIState::Idle:
            if (player.exists && distance < ai.detectradius) {
                ai.state = AIState::Chase;
            }
            break;

        case AIState::Chase:
            if (!player.exists || distance > ai.leashradius) {
                ai.state = AIState::Idle;
            }
            break;

        case AIState::Windup:
        case AIState::Lunge:
            break;

        case AIState::Recover:
            ai.timer -= dt;
            if (ai.timer <= 0.0f) {
                ai.state = AIState::Chase;
            }
            break;
        }

        if (navigator) {
            // walk toward the player until at the preferred distance; stand still while attacking
            navigator->hasdestination = ai.state == AIState::Chase && distance > ai.preferreddistance;
            navigator->destination = player.position;
        }
        if (ai.state != AIState::Windup && ai.state != AIState::Lunge) {
            setTelegraph(ecs, ent, 0.0f);
        }
        if (player.exists && distance > 1e-4f && ai.state != AIState::Lunge) {
            transform.rotation.y = glm::degrees(std::atan2(toplayer.x, toplayer.z));
        }
    }
}

void updateNavigation(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch)
{
    for (auto [ent, navigator, transform] : ecs.each<AINavigator, Lumos::Transform>()) {
        if (!navigator.hasdestination) {
            navigator.pathlength = 0;
            navigator.pathindex = 0;
            navigator.repathtimer = 0.0f;
            continue;
        }

        navigator.repathtimer -= dt;
        if (navigator.repathtimer <= 0.0f) {
            navigator.repathtimer = navigator.repathinterval;
            navigator.pathlength = findPath(grid, grid.cellAt(transform.position), grid.cellAt(navigator.destination),
                                      navigator.path, scratch);
            navigator.pathindex = 0;
        }

        glm::vec3 target = navigator.destination;
        while (navigator.pathindex < navigator.path.size()) {
            const glm::ivec2 cell = navigator.path[navigator.pathindex];
            const glm::vec3 waypoint{static_cast<float>(cell.x), transform.position.y, static_cast<float>(cell.y)};
            if (glm::length(flat(waypoint - transform.position)) < 0.2f) {
                ++navigator.pathindex;
                continue;
            }
            // the last cell is the destination's own cell: head for the destination directly
            if (navigator.pathindex + 1 < navigator.path.size()) {
                target = waypoint;
            }
            break;
        }

        const glm::vec3 velocity = safeNormalize(flat(target - transform.position), glm::vec3(0.0f)) * navigator.speed;
        transform.position = grid.moveAndSlide(transform.position, radiusOf(ecs, ent, 0.35f), velocity * dt);
    }
}

void updateMeleeAttacks(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch)
{
    const PlayerInfo player = playerInfo(ecs);
    struct Hit { glm::vec3 knockback; float amount; };
    std::pmr::vector<Hit> hits{scratch};

    for (auto [ent, ai, melee, transform] : ecs.each<AI, MeleeAttack, Lumos::Transform>()) {
        const glm::vec3 toplayer = flat(player.position - transform.position);
        const float distance = glm::length(toplayer);
        const float radius = radiusOf(ecs, ent, 0.35f);

        if (melee.phase == MeleeAttack::Phase::Ready && ai.state == AIState::Chase && player.exists && distance < melee.range) {
            melee.phase = MeleeAttack::Phase::Windup;
            melee.timer = melee.windup;
            ai.state = AIState::Windup;
        }

        switch (melee.phase) {
        case MeleeAttack::Phase::Ready:
            break;

        case MeleeAttack::Phase::Windup:
            melee.timer -= dt;
            melee.direction = safeNormalize(toplayer, melee.direction);
            setTelegraph(ecs, ent, 1.0f - std::clamp(melee.timer / melee.windup, 0.0f, 1.0f));
            if (melee.timer <= 0.0f) {
                melee.phase = MeleeAttack::Phase::Lunge;
                melee.timer = melee.lungeduration;
                melee.hit = false;
                ai.state = AIState::Lunge;
            }
            break;

        case MeleeAttack::Phase::Lunge:
            melee.timer -= dt;
            setTelegraph(ecs, ent, 1.0f);
            transform.position = grid.moveAndSlide(transform.position, radius, melee.direction * melee.lungespeed * dt);
            if (player.exists && !melee.hit) {
                const float reach = radius + player.radius + 0.1f;
                const glm::vec3 offset = flat(player.position - transform.position);
                if (glm::dot(offset, offset) < reach * reach) {
                    melee.hit = true;
                    hits.push_back({melee.direction * melee.knockback, melee.damage});
                }
            }
            if (melee.timer <= 0.0f) {
                melee.phase = MeleeAttack::Phase::Ready;
                ai.state = AIState::Recover;
                ai.timer = melee.recoverduration;
            }
            break;
        }
    }

    for (const auto& hit : hits) {
        damage(ecs, player.entity, hit.amount, hit.knockback);
    }
}

void updateRangedAttacks(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt, std::pmr::memory_resource* scratch)
{
    const PlayerInfo player = playerInfo(ecs);
    std::pmr::vector<BoltSpawn> spawns{scratch};

    for (auto [ent, ai, ranged, transform] : ecs.each<AI, RangedAttack, Lumos::Transform>()) {
        // an entity with both attacks: the melee one owns the windup once it has started
        if (ecs.hasComponent<MeleeAttack>(ent) && ecs.getComponent<MeleeAttack>(ent).phase != MeleeAttack::Phase::Ready) {
            continue;
        }
        const glm::vec3 toplayer = flat(player.position - transform.position);
        const float distance = glm::length(toplayer);

        if (ai.state == AIState::Chase && player.exists && distance <= ranged.range) {
            ai.state = AIState::Windup;
            ranged.timer = ranged.windup;
        }
        if (ai.state != AIState::Windup) {
            continue;
        }

        ranged.timer -= dt;
        setTelegraph(ecs, ent, 1.0f - std::clamp(ranged.timer / ranged.windup, 0.0f, 1.0f));
        if (ranged.timer <= 0.0f) {
            const glm::vec3 direction = safeNormalize(toplayer, glm::vec3(0.0f, 0.0f, 1.0f));
            const glm::vec3 start = transform.position + direction * (radiusOf(ecs, ent, 0.35f) + 0.2f);
            spawns.push_back({{start.x, bolt_height, start.z}, direction, ranged.projectilespeed, ranged.damage, true});
            ai.state = AIState::Recover;
            ai.timer = ranged.cooldown;
        }
    }

    for (const auto& spawn : spawns) {
        if (!grid.overlaps(spawn.position, 0.15f)) {
            spawnBolt(ecs, spawn);
        }
    }
}

void updateKnockback(Lumos::World::Ecs& ecs, const CollisionGrid& grid, float dt)
{
    for (auto [ent, knockback, transform] : ecs.each<Knockback, Lumos::Transform>()) {
        if (glm::dot(knockback.velocity, knockback.velocity) > 1e-6f) {
            transform.position = grid.moveAndSlide(transform.position, radiusOf(ecs, ent, 0.3f), knockback.velocity * dt);
        }
        knockback.velocity *= std::exp(-knockback.decay * dt);
    }
}

void updateHealth(Lumos::World::Ecs& ecs, float dt)
{
    for (auto [ent, health] : ecs.each<Health>()) {
        health.invulnerabletimer = std::max(0.0f, health.invulnerabletimer - dt);
        health.flashtimer = std::max(0.0f, health.flashtimer - dt);
        if (health.current > 0.0f) {
            continue;
        }

        if (ecs.hasComponent<PlayerController>(ent)) {
            // test respawn until there's a real death and home base
            auto& transform = ecs.getComponent<Lumos::Transform>(ent);
            auto& player = ecs.getComponent<PlayerController>(ent);
            transform.position = {0.0f, 0.6f, 0.0f};
            player.velocity = glm::vec3(0.0f);
            if (ecs.hasComponent<Knockback>(ent)) {
                ecs.getComponent<Knockback>(ent).velocity = glm::vec3(0.0f);
            }
            health.current = health.max;
            health.invulnerabletimer = 1.5f;
        } else {
            ecs.queueDestroy(ent);
        }
    }
}

void updateVisuals(Lumos::World::Ecs& ecs)
{
    const glm::vec4 white{1.0f};
    const glm::vec4 telegraphcolor{1.0f, 0.85f, 0.5f, 1.0f};

    for (auto [ent, base, mesh] : ecs.each<BaseColor, Lumos::CubeMesh>()) {
        mesh.color = base.color;
        mesh.emissive = 0.0f;

        if (ecs.hasComponent<Telegraph>(ent)) {
            const float amount = ecs.getComponent<Telegraph>(ent).amount;
            if (amount > 0.0f) {
                mesh.color = glm::mix(base.color, telegraphcolor, amount);
                mesh.emissive = amount;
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

void updateCameraFollow(Lumos::World::Ecs& ecs, const Lumos::Input& input, float dt)
{
    const PlayerInfo player = playerInfo(ecs);

    for (auto [ent, follow, camera] : ecs.each<CameraFollow, Lumos::Camera>()) {
        if (player.exists) {
            // frame-rate independent smoothing
            const float blend = 1.0f - std::exp(-follow.followspeed * dt);
            camera.target += (player.position - camera.target) * blend;
        }

        const float scroll = input.scrollDelta();
        if (scroll != 0.0f) {
            camera.distance *= std::pow(follow.zoomstep, -scroll);
            camera.distance = std::clamp(camera.distance, follow.mindistance, follow.maxdistance);
        }
    }
}

namespace
{
    Entity spawnEnemyBase(Lumos::World::Ecs& ecs, const char* name, glm::vec3 position, glm::vec3 scale, glm::vec4 color, float maxhealth)
    {
        auto enemy = ecs.createEntity(name);
        Lumos::Transform transform;
        transform.position = position;
        transform.scale = scale;
        ecs.addComponent(enemy, transform);
        ecs.addComponent(enemy, Lumos::CubeMesh{color});
        ecs.addComponent(enemy, BaseColor{color});
        ecs.addComponent(enemy, CircleCollider{0.35f});
        ecs.addComponent(enemy, Health{maxhealth, maxhealth});
        ecs.addComponent(enemy, Knockback{});
        ecs.addComponent(enemy, Telegraph{});
        return enemy;
    }
}

uint32_t spawnMeleeEnemy(Lumos::World::Ecs& ecs, glm::vec3 position)
{
    auto enemy = spawnEnemyBase(ecs, "meleeenemy", position, {0.7f, 0.9f, 0.7f}, {0.65f, 0.15f, 0.15f, 1.0f}, 3.0f);
    ecs.addComponent(enemy, AI{});
    ecs.addComponent(enemy, AINavigator{});
    ecs.addComponent(enemy, MeleeAttack{});
    return enemy;
}

uint32_t spawnRangedEnemy(Lumos::World::Ecs& ecs, glm::vec3 position)
{
    auto enemy = spawnEnemyBase(ecs, "rangedenemy", position, {0.6f, 1.1f, 0.6f}, {0.25f, 0.2f, 0.6f, 1.0f}, 2.0f);
    AI ai;
    ai.preferreddistance = 6.0f;
    ecs.addComponent(enemy, ai);
    AINavigator navigator;
    navigator.speed = 2.5f;
    ecs.addComponent(enemy, navigator);
    ecs.addComponent(enemy, RangedAttack{});
    return enemy;
}

size_t enemyCount(const Lumos::World::Ecs& ecs)
{
    size_t count = 0;
    for ([[maybe_unused]] auto ent : ecs.view<AI>()) {
        ++count;
    }
    return count;
}

void drawHud(Lumos::World::Ecs& ecs, glm::vec3 aimpoint, Lumos::DebugDraw& debugdraw)
{
    debugdraw.circle({aimpoint.x, 0.02f, aimpoint.z}, 0.25f, {1.0f, 0.7f, 0.3f}, 16);

    // health pips above heads, three stacked lines so they read thicker
    for (auto [ent, health, transform] : ecs.each<Health, Lumos::Transform>()) {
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

void drawCollisionDebug(Lumos::World::Ecs& ecs, const CollisionGrid& grid, Lumos::DebugDraw& debugdraw)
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
    for (auto [ent, collider, transform] : ecs.each<CircleCollider, Lumos::Transform>()) {
        debugdraw.circle({transform.position.x, 0.02f, transform.position.z}, collider.radius, collidercolor);
    }
    for (auto [ent, navigator, transform] : ecs.each<AINavigator, Lumos::Transform>()) {
        glm::vec3 previous = transform.position;
        previous.y = 0.05f;
        for (size_t i = navigator.pathindex; i < navigator.path.size(); ++i) {
            const glm::vec3 point{static_cast<float>(navigator.path[i].x), 0.05f, static_cast<float>(navigator.path[i].y)};
            debugdraw.line(previous, point, pathcolor);
            previous = point;
        }
    }
}
