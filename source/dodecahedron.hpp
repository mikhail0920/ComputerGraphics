#pragma once

#include <cmath>
#include <cstdint>

namespace application {

struct Vertex {
    float position[3];
    float normal[3];
    float uv[2];
};

struct Dodecahedron {
    Vertex vertices[12 * 5]{};
    uint16_t indices[12 * 9]{};

    Dodecahedron() {
        const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
        const float r = 1.0f / t;
        const float points[20][3] = {
            {-1.0, -1.0, -1.0}, {-1.0, -1.0,  1.0},
            {-1.0,  1.0, -1.0}, {-1.0,  1.0,  1.0},
            { 1.0, -1.0, -1.0}, { 1.0, -1.0,  1.0},
            { 1.0,  1.0, -1.0}, { 1.0,  1.0,  1.0},

            {0.0, -r, -t}, {0.0, -r, t},
            {0.0,  r, -t}, {0.0,  r, t},

            {-r, -t, 0.0}, {-r, t, 0.0},
            { r, -t, 0.0}, { r, t, 0.0},

            {-t, 0.0, -r}, {t, 0.0, -r},
            {-t, 0.0,  r}, {t, 0.0,  r}
        };
        const int faces[60] = {
             3, 11,  7, 15, 13,
             7, 19, 17,  6, 15,
            17,  4,  8, 10,  6,
             8,  0, 16,  2, 10,
             0, 12,  1, 18, 16,
             6, 10,  2, 13, 15,
             2, 16, 18,  3, 13,
            18,  1,  9, 11,  3,
             4, 14, 12,  0,  8,
            11,  9,  5, 19,  7,
            19,  5, 14,  4, 17,
             1, 12, 14,  5,  9
        };
        const int triangles[9] = {0,1,2, 0,2,3, 0,3,4};

        for (int face = 0; face < 12; ++face) {
            const int start = face * 5;
            // The face centre points along the outward normal of a regular solid.
            float centre[3]{};
            for (int i = 0; i < 5; ++i)
                for (int k = 0; k < 3; ++k)
                    centre[k] += points[faces[start + i]][k] / 5.0f;

            for (int i = 0; i < 5; ++i) {
                Vertex& vertex = vertices[start + i];
                for (int k = 0; k < 3; ++k) {
                    vertex.position[k] = points[faces[start + i]][k];
                    vertex.normal[k] = centre[k]; // normalized after scaling in the shader
                }
                // Place five corners on a circle inside the texture.
                const float angle = 2.0f * 3.14159265f * i / 5;
                vertex.uv[0] = 0.5f + 0.49f * std::sin(angle);
                vertex.uv[1] = 0.5f - 0.49f * std::cos(angle);
            }
            for (int i = 0; i < 9; ++i)
                indices[face * 9 + i] = uint16_t(start + triangles[i]);
        }
    }
};

} // namespace application
