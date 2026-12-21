#pragma once
#include "types.h"

namespace Lumos
{
    struct RenderStats
    {
        f32 fencems = 0.0f;   // CPU waiting for GPU
        f32 acquirems = 0.0f; // may be blocked when vsync on
        f32 presentms = 0.0f; // may be blocked when vsync on
        f32 preparems = 0.0f; // prepare frame
        f32 recordms = 0.0f;  // recordcommandbuf
        f32 submitms = 0.0f;  // end cmdbuf + reset + que submit
        f32 gpuframes = 0.0f;
        f32 gpuscenes = 0.0f;
        f32 gpuuims = 0.0f;
        u32 instances = 0;
        u32 drawcalls = 0;
        bool gpuvalid = false; //is the timestaps supported?
    };
} // namespace Lumos
