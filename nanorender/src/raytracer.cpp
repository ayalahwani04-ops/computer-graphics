#include "raytracer.h"
#include "MiniFB.h" // for MFB_RGB
#include <cmath>
#include <vector>
#include <chrono> // to measure how long a frame takes

// ---------------------------------------------------------------------------
// The scene. The camera sits at (0,0,0) and looks down the -Z axis (same
// convention as OpenGL / GLM), so objects need a negative Z to be in front.
// ---------------------------------------------------------------------------
static std::vector<Sphere> g_spheres = {
    //  center                        radius  color                           shininess reflectivity
    { glm::vec3( 0.0f, 0.0f, -5.0f), 1.0f, glm::vec3(1.0f, 0.2f, 0.2f), 32.0f,  0.4f }, // red, middle
    { glm::vec3(-2.2f,-0.4f, -6.0f), 0.6f, glm::vec3(0.2f, 0.8f, 0.3f), 8.0f,   0.0f }, // green, left (matte)
    { glm::vec3( 2.0f,-0.3f, -4.5f), 0.7f, glm::vec3(0.2f, 0.4f, 1.0f), 128.0f, 0.7f }, // blue, right (shiny mirror)
};

// The floor: y = -1, so the red sphere (radius 1 at y = 0) sits on it.
static Plane g_floor = { -1.0f, glm::vec3(0.9f), glm::vec3(0.3f), 16.0f, 0.3f };

// One light, up and to the left.
static RTLight g_rt_light = { glm::vec3(-3.0f, 3.0f, -2.0f), glm::vec3(1.0f) };

// How much light reaches surfaces from "everywhere" (the ambient term).
static const float AMBIENT = 0.1f;
// How strong the white specular highlight is.
static const float SPECULAR_STRENGTH = 0.6f;

// Step 6: the settings the UI can change, with their starting values.
// The order matches the fields in RTSettings (raytracer.h).
RTSettings g_rt_settings = {
    0.0f, 0.0f, 0.0f,    // camera position
    -3.0f, 3.0f, -2.0f,  // light position
    1, 1,                // shadows on, reflections on
    3.0f,                // max depth: how many times a ray may bounce between
                         // mirrors. Without a limit, two mirrors facing each
                         // other would make trace() call itself forever.
    0.7f, 0.3f,          // blue ball and floor reflectivity
    2.0f,                // pixel size
    0.0f                 // last frame time (filled in by raytrace_render)
};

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

// Ray-plane intersection for the floor y = h.
// The ray's height is origin.y + t * dir.y. Setting it equal to h gives
//     t = (h - origin.y) / dir.y
// If dir.y is (almost) 0 the ray is parallel to the floor and never hits it.
static float intersect_plane(const Ray& ray, const Plane& p) {
    if (fabsf(ray.dir.y) < 1e-6f) return -1.0f;
    float t = (p.height - ray.origin.y) / ray.dir.y;
    return (t > 0.001f) ? t : -1.0f; // a negative t means the floor is behind us
}

// Checkerboard: the floor is split into 1x1 squares. floor() gives the
// square's integer x and z. If their sum is even we use color_a, else color_b.
// (& 1 is used instead of % 2 because % gives -1 for negative odd numbers.)
static glm::vec3 checker_color(const Plane& p, glm::vec3 point) {
    int ix = (int)floorf(point.x);
    int iz = (int)floorf(point.z);
    return ((ix + iz) & 1) == 0 ? p.color_a : p.color_b;
}

// Tests the ray against every object and keeps the closest hit.
// This is how a ray tracer solves visibility, instead of the z-buffer of hw4.
// Returns true and fills 'hit' if something was hit.
static bool find_closest_hit(const Ray& ray, HitInfo& hit) {
    hit.t = 1e30f;
    bool found = false;

    for (const Sphere& s : g_spheres) {
        float t = intersect_sphere(ray, s);
        if (t > 0.0f && t < hit.t) {
            hit.t = t;
            hit.point = ray.origin + t * ray.dir;
            hit.normal = glm::normalize(hit.point - s.center); // center -> point
            hit.color = s.color;
            hit.shininess = s.shininess;
            hit.reflectivity = s.reflectivity;
            found = true;
        }
    }

    float t = intersect_plane(ray, g_floor);
    if (t > 0.0f && t < hit.t) {
        hit.t = t;
        hit.point = ray.origin + t * ray.dir;
        hit.normal = glm::vec3(0.0f, 1.0f, 0.0f); // the floor always faces up
        hit.color = checker_color(g_floor, hit.point);
        hit.shininess = g_floor.shininess;
        hit.reflectivity = g_floor.reflectivity;
        found = true;
    }
    return found;
}

// Shadow test: is there any object between 'point' and the light?
// We shoot a second ray (a "shadow ray") from the point towards the light.
// If it hits something closer than the light, the light is blocked.
static bool in_shadow(glm::vec3 point, glm::vec3 normal) {
    glm::vec3 to_light = g_rt_light.position - point;
    float light_dist = glm::length(to_light);
    // Start the ray a tiny bit above the surface. Without this, rounding
    // errors make the ray hit the surface it starts on, and we get random
    // black dots all over the objects ("shadow acne").
    Ray shadow_ray = { point + normal * 0.001f, to_light / light_dist };
    HitInfo blocker;
    return find_closest_hit(shadow_ray, blocker) && blocker.t < light_dist;
}

// Phong lighting at a hit point (same formula as hw5).
static glm::vec3 shade(const Ray& ray, const HitInfo& hit) {
    glm::vec3 n = hit.normal;
    glm::vec3 l = glm::normalize(g_rt_light.position - hit.point); // towards the light
    glm::vec3 v = -ray.dir;                                        // towards the camera
    glm::vec3 r = glm::reflect(-l, n);                             // mirrored light direction

    // Ambient: a small constant so the dark side is not pure black.
    glm::vec3 ambient = AMBIENT * hit.color;

    // Step 4: if the light is blocked, only the ambient light reaches here.
    // Step 6: the UI can turn shadows off.
    if (g_rt_settings.shadows && in_shadow(hit.point, n))
        return ambient;

    // Diffuse (Lambert): brightest when the surface faces the light.
    float diff = glm::max(glm::dot(n, l), 0.0f);
    glm::vec3 diffuse = diff * hit.color * g_rt_light.color;
    // Specular: a white highlight where the reflected light points at the camera.
    float spec = 0.0f;
    if (diff > 0.0f) // no highlight on the side facing away from the light
        spec = powf(glm::max(glm::dot(r, v), 0.0f), hit.shininess);
    glm::vec3 specular = SPECULAR_STRENGTH * spec * g_rt_light.color;

    return ambient + diffuse + specular;
}

// Color of the sky when a ray hits nothing: white at the bottom,
// light blue at the top, blended by the ray's Y direction.
static glm::vec3 background(const Ray& ray) {
    float k = 0.5f * (ray.dir.y + 1.0f); // dir.y in [-1,1] -> k in [0,1]
    return (1.0f - k) * glm::vec3(1.0f) + k * glm::vec3(0.5f, 0.7f, 1.0f);
}

// Follows one ray into the scene and returns the color it sees.
// 'depth' is how many more bounces we are allowed (starts at the "Max bounces" slider value).
static glm::vec3 trace(const Ray& ray, int depth) {
    HitInfo hit;
    if (!find_closest_hit(ray, hit)) return background(ray);

    // The surface's own color, with lighting and shadows (steps 2-4).
    glm::vec3 local = shade(ray, hit);

    // Step 5: reflections. Stop if the surface is not a mirror,
    // or if we already bounced too many times.
    // Step 6: the UI can turn reflections off.
    if (!g_rt_settings.reflections || hit.reflectivity <= 0.0f || depth <= 0)
        return local;

    // Mirror the incoming direction around the normal: R = D - 2(D.N)N.
    // Then trace a new ray in that direction to see what the mirror shows.
    // Like the shadow ray, it starts a tiny bit above the surface.
    glm::vec3 refl_dir = glm::reflect(ray.dir, hit.normal);
    Ray refl_ray = { hit.point + hit.normal * 0.001f, refl_dir };
    glm::vec3 reflected = trace(refl_ray, depth - 1); // recursion!

    // Blend: a reflectivity of 0.4 means 60% own color + 40% reflection.
    float k = hit.reflectivity;
    return (1.0f - k) * local + k * reflected;
}

// Converts a 0..1 float color into a 32-bit framebuffer pixel.
static uint32_t to_pixel(glm::vec3 c) {
    c = glm::clamp(c, 0.0f, 1.0f);
    return MFB_RGB((uint8_t)(c.r * 255.0f),
                   (uint8_t)(c.g * 255.0f),
                   (uint8_t)(c.b * 255.0f));
}

void raytrace_render(uint32_t* buffer, int width, int height, int pixel_size) {
    // Start the stopwatch, to show the render time in the UI.
    auto start = std::chrono::high_resolution_clock::now();

    // Step 6: copy the current UI values into the scene before tracing.
    if (pixel_size < 1) pixel_size = 1;
    g_rt_light.position = glm::vec3(g_rt_settings.light_x, g_rt_settings.light_y, g_rt_settings.light_z);
    g_spheres[2].reflectivity = g_rt_settings.ball_reflectivity; // [2] = the blue sphere
    g_floor.reflectivity = g_rt_settings.floor_reflectivity;
    int max_depth = (int)g_rt_settings.max_depth;

    glm::vec3 cam_pos(g_rt_settings.cam_x, g_rt_settings.cam_y, g_rt_settings.cam_z);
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

            uint32_t color = to_pixel(trace(ray, max_depth));

            // Fill the whole pixel_size x pixel_size block with this color.
            for (int dy = 0; dy < pixel_size && y + dy < height; dy++)
                for (int dx = 0; dx < pixel_size && x + dx < width; dx++)
                    buffer[(y + dy) * width + (x + dx)] = color;
        }
    }

    // Stop the stopwatch and save the time in milliseconds.
    auto end = std::chrono::high_resolution_clock::now();
    g_rt_settings.last_frame_ms = std::chrono::duration<float, std::milli>(end - start).count();
}
