#pragma once

class Ecs;
namespace Lumos
{
    class Input;
}

void updatePlayerMovement(Ecs& ecs, const Lumos::Input& input, float dt);
void updateCameraFollow(Ecs& ecs, const Lumos::Input& input, float dt);
