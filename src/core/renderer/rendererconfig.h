#pragma once
#include "types.h"
#include <string>

namespace Lumos
{
    struct RendererConfig
    {
        std::string name = "";
        u32 framesinflight = 2;
        u32 internalwidth = 640;
        u32 internalheight = 320;
        bool validationlayers = true;
        bool vsync = true;
    };
} //namespace Lumos
