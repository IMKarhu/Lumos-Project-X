#pragma once
#include <vulkan/vulkan.h>

namespace Lumos
{
    class IApplication;
    class Overlay
    {
        public:
            virtual ~Overlay() = default;
            virtual void beginFrame() = 0;
            virtual void draw(IApplication& app) = 0;
            virtual void record(VkCommandBuffer cmdbuf) = 0;
            virtual bool wantsMouse() = 0;
            virtual bool wantskeyboard() = 0;
        private:
    };
}
