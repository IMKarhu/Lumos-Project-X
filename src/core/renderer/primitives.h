#pragma once
#include "types.h"
#include <array>
#include "vertex.h"

namespace Lumos::Primitives
{
    inline const std::array CUBEVERTICES {
        Vertex{ {-0.5f, -0.5f,  0.5f}, { 0,  0,  1}, {0, 1}}, //front
        Vertex{ { 0.5f, -0.5f,  0.5f}, { 0,  0,  1}, {1, 1}},
        Vertex{ { 0.5f,  0.5f,  0.5f}, { 0,  0,  1}, {1, 0}},
        Vertex{ {-0.5f,  0.5f,  0.5f}, { 0,  0,  1}, {0, 0}},

        Vertex{ {-0.5f, -0.5f, -0.5f}, { 0,  0, -1}, {1, 1}}, //back
        Vertex{ { 0.5f, -0.5f, -0.5f}, { 0,  0, -1}, {0, 1}},
        Vertex{ { 0.5f,  0.5f, -0.5f}, { 0,  0, -1}, {0, 0}},
        Vertex{ {-0.5f,  0.5f, -0.5f}, { 0,  0, -1}, {1, 0}},

        Vertex{ { 0.5f, -0.5f,  0.5f}, { 1,  0,  0}, {0, 1}}, //right
        Vertex{ { 0.5f, -0.5f, -0.5f}, { 1,  0,  0}, {1, 1}},
        Vertex{ { 0.5f,  0.5f, -0.5f}, { 1,  0,  0}, {1, 0}},
        Vertex{ { 0.5f,  0.5f,  0.5f}, { 1,  0,  0}, {0, 0}},

        Vertex{ {-0.5f, -0.5f, -0.5f}, {-1,  0,  0}, {0, 1}}, //left
        Vertex{ {-0.5f, -0.5f,  0.5f}, {-1,  0,  0}, {1, 1}},
        Vertex{ {-0.5f,  0.5f,  0.5f}, {-1,  0,  0}, {1, 0}},
        Vertex{ {-0.5f,  0.5f, -0.5f}, {-1,  0,  0}, {0, 0}},

        Vertex{ {-0.5f,  0.5f,  0.5f}, { 0,  1,  0}, {0, 1}}, //top
        Vertex{ { 0.5f,  0.5f,  0.5f}, { 0,  1,  0}, {1, 1}},
        Vertex{ { 0.5f,  0.5f, -0.5f}, { 0,  1,  0}, {1, 0}},
        Vertex{ {-0.5f,  0.5f, -0.5f}, { 0,  1,  0}, {0, 0}},

        Vertex{ {-0.5f, -0.5f, -0.5f}, { 0, -1,  0}, {0, 1}}, //bottom
        Vertex{ { 0.5f, -0.5f, -0.5f}, { 0, -1,  0}, {1, 1}},
        Vertex{ { 0.5f, -0.5f,  0.5f}, { 0, -1,  0}, {1, 0}},
        Vertex{ {-0.5f, -0.5f,  0.5f}, { 0, -1,  0}, {0, 0}}
    };

    inline const std::array<u32, 36> CUBEINDICES {
        0,  1,  2,  0,  2,  3, // front
        4,  6,  5,  4,  7,  6, // back
        8,  9, 10,  8, 10, 11, // right
        12, 13, 14, 12, 14, 15, // left
        16, 17, 18, 16, 18, 19, // top
        20, 21, 22, 20, 22, 23  // bottom
    };
} //namespace Lumos::Primitives
