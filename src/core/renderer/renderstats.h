#pragma once
#include <cstdint>

namespace Lumos
{
    struct RenderStats
    {
        float fencems = 0.0f;   // CPU waiting for GPU
        float acquirems = 0.0f; // may be blocked when vsync on
        float presentms = 0.0f; // may be blocked when vsync on
        float preparems = 0.0f; // prepare frame
        float recordms = 0.0f;  // recordcommandbuf
        float submitms = 0.0f;  // end cmdbuf + reset + que submit
        uint32_t instances = 0;
        uint32_t drawcalls = 0;
    };
} // namespace Lumos
