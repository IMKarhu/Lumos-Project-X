#pragma once
#include <vector>
#include <cstdint>
#include "vertex.h"

namespace Lumos
{
    struct MeshData
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    namespace Primitives
    {
        inline MeshData cube()
        {
            MeshData mesh;
            mesh.vertices = {
                { {-0.5f, -0.5f,  0.5f}, { 0,  0,  1} }, //front
                { { 0.5f, -0.5f,  0.5f}, { 0,  0,  1} },
                { { 0.5f,  0.5f,  0.5f}, { 0,  0,  1} },
                { {-0.5f,  0.5f,  0.5f}, { 0,  0,  1} },

                { {-0.5f, -0.5f, -0.5f}, { 0,  0, -1} }, //back
                { { 0.5f, -0.5f, -0.5f}, { 0,  0, -1} },
                { { 0.5f,  0.5f, -0.5f}, { 0,  0, -1} },
                { {-0.5f,  0.5f, -0.5f}, { 0,  0, -1} },

                { { 0.5f, -0.5f,  0.5f}, { 1,  0,  0} }, //right
                { { 0.5f, -0.5f, -0.5f}, { 1,  0,  0} },
                { { 0.5f,  0.5f, -0.5f}, { 1,  0,  0} },
                { { 0.5f,  0.5f,  0.5f}, { 1,  0,  0} },

                { {-0.5f, -0.5f, -0.5f}, {-1,  0,  0} }, //left
                { {-0.5f, -0.5f,  0.5f}, {-1,  0,  0} },
                { {-0.5f,  0.5f,  0.5f}, {-1,  0,  0} },
                { {-0.5f,  0.5f, -0.5f}, {-1,  0,  0} },

                { {-0.5f,  0.5f,  0.5f}, { 0,  1,  0} }, //top
                { { 0.5f,  0.5f,  0.5f}, { 0,  1,  0} },
                { { 0.5f,  0.5f, -0.5f}, { 0,  1,  0} },
                { {-0.5f,  0.5f, -0.5f}, { 0,  1,  0} },

                { {-0.5f, -0.5f, -0.5f}, { 0, -1,  0} }, //bottom
                { { 0.5f, -0.5f, -0.5f}, { 0, -1,  0} },
                { { 0.5f, -0.5f,  0.5f}, { 0, -1,  0} },
                { {-0.5f, -0.5f,  0.5f}, { 0, -1,  0} }
            };
            mesh.indices = {
                 0,  1,  2,  0,  2,  3, // front
                 4,  6,  5,  4,  7,  6, // back
                 8,  9, 10,  8, 10, 11, // right
                12, 13, 14, 12, 14, 15, // left
                16, 17, 18, 16, 18, 19, // top
                20, 21, 22, 20, 22, 23  // bottom
            };
            return mesh;
        }
    } //namespace Primitives
} //namespace Lumos
