#include "raytracer.h"
#include "MiniFB.h" // for MFB_RGB
#include <cmath>
#include <vector>

// ---------------------------------------------------------------------------
// The scene: a list of spheres. The camera sits at (0,0,0) and looks
// down the -Z axis (same convention as OpenGL / GLM), so objects need a
// negative Z to be in front of it.
// ---------------------------------------------------------------------------
static std::vector<Sphere> g_spheres = {
    { glm::vec3(0.0f, 0.0f, -5.0f), 1.0f, glm::vec3(1.0f, 0.2f, 0.2f), 32.0f }, // red
};

// One light, up and to the left of the sphere.
static RTLight g_rt_light = { glm::vec3(-3.0f, 3.0f, -2.0f), glm::vec3(1.0f) };

// How much light reaches surfaces from "everywhere" (the ambient term).
static const float AMBIENT = 0.1f;
// How strong the white specular highlight is.
static const float SPECULAR_STRENGTH = 0.6f;

// Ray-sphere intersection.
// A point P is on the sphere when |P - center|^2 = radius^2.
// Put P = origin + t*dir into it and we get a quadratic equation in t:
//     t^2 + 2*b*t + c = 0   (a = 1 because dir has length 1)
// where b = dot(oc, dir), c = dot(oc, oc) - r^2, and oc = origin - center.
// Returns the nearest t in front of the ray, or -1 if the ray misses.
static float intersect_sphere(const Ray& ray, const Sphere& s) {
    glm::vec3 oc = ray.origin - s.center;
    float b = glm::dot(oc, ray.dir);
    float c = glm::dot(oc, oc) - s.radius * s.radius;
    float disc = b * b - c;          // discriminant (already divided by 4)
    if (disc < 0.0f) return -1.0f;   // no real solution: the ray misses
    float sq = sqrtf(disc);
    float t = -b - sq;               // the nearer of the two solutions
    if (t > 0.001f) return t;
    t = -b + sq;                     // the farther one (camera inside sphere)
    if (t > 0.001f) return t;
    return -1.0f;                    // the sphere is behind the camera
}

// Color of the sky when a ray hits nothing: white at the bottom,
// light blue at the top, blended by the ray's Y direction.
static glm::vec3 background(const Ray& ray) {
    float k = 0.5f * (ray.dir.y + 1.0f); // dir.y in [-1,1] -> k in [0,1]
    return (1.0f - k) * glm::vec3(1.0f) + k * glm::vec3(0.5f, 0.7f, 1.0f);
}

// Follows one ray into the scene and returns the color it sees.
static glm::vec3 trace(const Ray& ray) {
    float closest_t = 1e30f;
    const Sphere* hit = nullptr;
    // Test every sphere and keep the closest hit. This is how a ray tracer
    // solves visibility, instead of the z-buffer we used in hw4.
    for (const Sphere& s : g_spheres) {
        float t = intersect_sphere(ray, s);
        if (t > 0.0f && t < closest_t) {
            closest_t = t;
            hit = &s;
        }
    }
    if (!hit) return background(ray);

    // --- Step 2: Phong lighting at the hit point ---
    // The exact 3D point where the ray hits the sphere.
    glm::vec3 p = ray.origin + closest_t * ray.dir;
    // The sphere's normal is the direction from its center to the point.
    // A ray tracer gets an exact normal for every pixel, so this is
    // per-pixel (Phong) shading for free, without interpolating like hw5.
    glm::vec3 n = glm::normalize(p - hit->center);
    glm::vec3 l = glm::normalize(g_rt_light.position - p); // towards the light
    glm::vec3 v = -ray.dir;                                // towards the camera
    glm::vec3 r = glm::reflect(-l, n);                     // mirrored light direction

    // Ambient: a small constant so the dark side is not pure black.
    glm::vec3 ambient = AMBIENT * hit->color;
    // Diffuse (Lambert): brightest when the surface faces the light.
    float diff = glm::max(glm::dot(n, l), 0.0f);
    glm::vec3 diffuse = diff * hit->color * g_rt_light.color;
    // Specular: a white highlight where the reflected light points at the camera.
    float spec = 0.0f;
    if (diff > 0.0f) // no highlight on the side facing away from the light
        spec = powf(glm::max(glm::dot(r, v), 0.0f), hit->shininess);
    glm::vec3 specular = SPECULAR_STRENGTH * spec * g_rt_light.color;

    return ambient + diffuse + specular;
}

// Converts a 0..1 float color into a 32-bit framebuffer pixel.
static uint32_t to_pixel(glm::vec3 c) {
    c = glm::clamp(c, 0.0f, 1.0f);
    return MFB_RGB((uint8_t)(c.r * 255.0f),
                   (uint8_t)(c.g * 255.0f),
                   (uint8_t)(c.b * 255.0f));
}

void raytrace_render(uint32_t* buffer, int width, int height, int pixel_size) {
    glm::vec3 cam_pos(0.0f, 0.0f, 0.0f);
    float fov = glm::radians(60.0f);            // vertical field of view
    float scale = tanf(fov * 0.5f);             // half-height of the image plane at distance 1
    float aspect = (float)width / (float)height;

    for (int y = 0; y < height; y += pixel_size) {
        for (int x = 0; x < width; x += pixel_size) {
            // Center of this pixel block, mapped to [-1, 1].
            // Screen Y grows downward, so we flip it to make +Y point up.
            float u = 2.0f * (x + 0.5f * pixel_size) / width - 1.0f;
            float v = 1.0f - 2.0f * (y + 0.5f * pixel_size) / height;

            // Point on an image plane 1 unit in front of the camera.
            glm::vec3 dir(u * aspect * scale, v * scale, -1.0f);
            Ray ray = { cam_pos, glm::normalize(dir) };

            uint32_t color = to_pixel(trace(ray));

            // Fill the whole pixel_size x pixel_size block with this color.
            for (int dy = 0; dy < pixel_size && y + dy < height; dy++)
                for (int dx = 0; dx < pixel_size && x + dx < width; dx++)
                    buffer[(y + dy) * width + (x + dx)] = color;
        }
    }
}