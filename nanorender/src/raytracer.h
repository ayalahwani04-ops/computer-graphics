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
    float reflectivity; // 0 = not a mirror at all, 1 = perfect mirror
};

// An infinite flat floor: all points with y = height.
// It is drawn as a checkerboard of two colors.
struct Plane {
    float height;
    glm::vec3 color_a;
    glm::vec3 color_b;
    float shininess;
    float reflectivity; // 0 = not a mirror at all, 1 = perfect mirror
};

// A point light, like in hw5: a position and an intensity per color.
struct RTLight {
    glm::vec3 position;
    glm::vec3 color;
};

// Everything we need to know about the point where a ray hit something.
// Spheres and the plane both fill in this same struct, so the lighting
// code does not need to know which kind of object was hit.
struct HitInfo {
    float t;            // distance along the ray
    glm::vec3 point;    // the 3D hit point
    glm::vec3 normal;   // surface normal at that point (length 1)
    glm::vec3 color;    // surface color at that point
    float shininess;    // Phong exponent of the surface
    float reflectivity; // how much of a mirror the surface is (0..1)
};

// Settings that the UI can change while the program runs (step 6).
// main.cpp passes pointers to these fields to MicroUI sliders/checkboxes,
// like slider_val in hw1. Sliders work with float, checkboxes with int.
struct RTSettings {
    float cam_x, cam_y, cam_z;        // camera position
    float light_x, light_y, light_z;  // light position
    int shadows;                      // 1 = shadow rays on, 0 = off
    int reflections;                  // 1 = reflection rays on, 0 = off
    float max_depth;                  // max mirror bounces (used as int)
    float ball_reflectivity;          // how much of a mirror the blue ball is
    float floor_reflectivity;         // how much of a mirror the floor is
    float pixel_size;                 // 1 = full quality, bigger = faster (used as int)
    float last_frame_ms;              // measured render time, shown in the UI
};

// The one settings object. 'extern' means: it is defined in raytracer.cpp,
// and other files (main.cpp) may use it.
extern RTSettings g_rt_settings;

// Draws the ray traced scene into 'buffer' (width x height pixels).
// pixel_size = 1 traces one ray per pixel. pixel_size = 2 traces one ray
// per 2x2 block of pixels, which is 4 times faster but looks blockier.
void raytrace_render(uint32_t* buffer, int width, int height, int pixel_size);
