#include "gameplaysystems.h"
#include "gamecomponents.h"
#include "ecs/ecs.h"
#include "windowing/input.h"
#include "windowing/window.h"
#include <algorithm>
#include <cmath>

namespace
{
    glm::vec3 moveTowards(glm::vec3 current, glm::vec3 target, float maxstep)
    {
        const glm::vec3 delta = target - current;
        const float length = glm::length(delta);
        if (length <= maxstep || length == 0.0f) {
            return target;
        }
        return current + delta / length * maxstep;
    }

    float cameraYaw(const Ecs& ecs)
    {
        for (auto ent : ecs.view<Lumos::Camera>()) {
            return ecs.getComponent<Lumos::Camera>(ent).yaw;
        }
        return 0.0f;
    }
}

void updatePlayerMovement(Ecs& ecs, const Lumos::Input& input, float dt)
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

    for (auto ent : ecs.view<PlayerController, Lumos::Transform3D>()) {
        auto& player = ecs.getComponent<PlayerController>(ent);
        auto& transform = ecs.getComponent<Lumos::Transform3D>(ent);

        const float rate = moving ? player.acceleration : player.deceleration;
        player.velocity = moveTowards(player.velocity, wish * player.maxspeed, rate * dt);
        transform.position += player.velocity * dt;

        if (glm::length(player.velocity) > 0.01f) {
            transform.rotation.y = glm::degrees(std::atan2(player.velocity.x, player.velocity.z));
        }
    }
}

void updateCameraFollow(Ecs& ecs, const Lumos::Input& input, float dt)
{
    bool hasplayer = false;
    glm::vec3 playerposition{0.0f};
    for (auto ent : ecs.view<PlayerController, Lumos::Transform3D>()) {
        playerposition = ecs.getComponent<Lumos::Transform3D>(ent).position;
        hasplayer = true;
        break;
    }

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
