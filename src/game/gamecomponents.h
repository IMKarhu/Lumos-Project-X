#pragma once
#include <glm/glm.hpp>

struct PlayerController
{
    float maxspeed = 6.0f;
    float acceleration = 45.0f;
    float deceleration = 60.0f;
    glm::vec3 velocity{0.0f};
};

struct CameraFollow
{
    float followspeed = 8.0f;
    float mindistance = 8.0f;
    float maxdistance = 40.0f;
    float zoomstep = 1.1f;
};
