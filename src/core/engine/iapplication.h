#pragma once

namespace Lumos
{
    namespace World
    {
        class Ecs;
    }

    class IApplication
    {
    public:
        virtual ~IApplication() = default;
        virtual void fixedUpdate(float dt) = 0;
        virtual void update(float dt, float alpha) = 0;
        virtual World::Ecs& world() = 0;
    };
} //namespace Lumos
