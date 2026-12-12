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
        float gpuframes = 0.0f;
        float gpuscenes = 0.0f;
        float gpuuims = 0.0f;
        uint32_t instances = 0;
        uint32_t drawcalls = 0;
        bool gpuvalid = false; //is the timestaps supported?
    };
} // namespace Lumos
