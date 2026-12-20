#pragma once
#include <stdint.h>
#include <glm/glm.hpp>

// A ray starts at 'origin' and goes in direction 'dir' (length 1).
// Every point on the ray is: origin + t * dir, for t >= 0.
struct Ray {
    glm::vec3 origin;
    glm::vec3 dir;
};

// A sphere is a center point and a radius. 'color' is RGB in 0..1.
// 'shininess' is the Phong exponent: bigger = smaller, sharper highlight.
struct Sphere {
    glm::vec3 center;
    float radius;
    glm::vec3 color;
    float shininess;
};

// A point light, like in hw5: a position and an intensity per color.
struct RTLight {
    glm::vec3 position;
    glm::vec3 color;
};

// Draws the ray traced scene into 'buffer' (width x height pixels).
// pixel_size = 1 traces one ray per pixel. pixel_size = 2 traces one ray
// per 2x2 block of pixels, which is 4 times faster but looks blockier.
void raytrace_render(uint32_t* buffer, int width, int height, int pixel_size);