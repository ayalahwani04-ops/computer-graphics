# Final Project: A Simple Ray Tracer

## Overview
In assignments 1 to 5 I built a **rasterizer**. It takes each triangle, projects it onto the screen, and fills the pixels it covers. In this project I add a second renderer to NanoRender, a **ray tracer**, which works the other way around. For each pixel it shoots a ray from the camera into the scene and asks: "what does this ray hit first?" A checkbox in the UI switches between the two renderers.

## Step 1: Camera rays and ray-sphere intersection

### Approach
The ray tracer code lives in its own files, `src/raytracer.h` and `src/raytracer.cpp`, so it stays separate from the rasterizer.

**Rays.** A ray has an origin $O$ and a unit direction $D$. Every point on it is $P(t) = O + tD$, for $t \ge 0$.

**Generating a ray per pixel.** The camera sits at the origin and looks down $-Z$, like in GLM. For pixel $(x, y)$, I map its center to $u, v \in [-1, 1]$ (flipping $v$, because screen Y grows downward), and aim the ray at the point $(u \cdot aspect \cdot \tan(fov/2),\ v \cdot \tan(fov/2),\ -1)$ on an image plane one unit in front of the camera. The field of view is 60°, as in my hw3 perspective projection.

**Ray-sphere intersection.** A point is on a sphere when $|P - C|^2 = r^2$. Substituting $P = O + tD$ gives a quadratic in $t$:

$$t^2 + 2bt + c = 0, \quad b = (O - C)\cdot D, \quad c = |O - C|^2 - r^2$$

If the discriminant $b^2 - c$ is negative, the ray misses. Otherwise the nearest hit is $t = -b - \sqrt{b^2 - c}$. I ignore hits with $t$ close to 0 or negative, because those are behind the camera.

**Visibility.** The ray is tested against every sphere and only the smallest $t$ is kept. This replaces the z-buffer from hw4: the closest hit along the ray is automatically the visible surface.

**Background.** Rays that hit nothing get a sky gradient blended by the ray's Y direction.

**Speed.** The window is 1600×1200, which is almost 2 million rays per frame. To keep it interactive, `raytrace_render` has a `pixel_size` parameter. With `pixel_size = 2`, one ray colors a 2×2 block, so the work is divided by 4.

### Result
A red sphere at $(0, 0, -5)$ with radius 1, in front of the sky gradient. No lighting yet, so it looks like a flat disk.

![Step 1: one sphere](./assets/project_step1_sphere.png)

## Step 2: Phong lighting

### Approach
In step 1, every hit pixel got the same flat color. Now, when a ray hits a sphere, I compute the lighting at the exact hit point with the same **Phong reflection model** I used in hw5:

1. **Hit point:** $P = O + tD$, using the $t$ found by the intersection test.
2. **Normal:** for a sphere, the normal is the direction from the center to the point, $N = \frac{P - C}{|P - C|}$.
3. **Vectors:** $L$ points from $P$ to the light, $V = -D$ points back to the camera, and $R = \text{reflect}(-L, N)$ is the light direction mirrored around the normal.
4. **Color:**

$$color = k_a \cdot c + \max(N \cdot L, 0) \cdot c + k_s \cdot \max(R \cdot V, 0)^{shininess}$$

where $c$ is the sphere's color, $k_a = 0.1$ is the ambient strength and $k_s = 0.6$ is the specular strength. I skip the specular term when $N \cdot L \le 0$, so the side facing away from the light gets no highlight.

The scene has one point light at $(-3, 3, -2)$, above and to the left of the sphere. The sphere's shininess is 32.

**Ray tracing vs. my hw5 rasterizer.** In hw5, Phong shading needed vertex normals that were interpolated across each triangle with barycentric coordinates. Here, the sphere is a perfect mathematical shape, so every pixel gets its exact normal directly from the hit point. No interpolation is needed, and the edge of the sphere is perfectly round, not made of triangles.

### Result
The sphere now looks round and 3D: bright where it faces the light, dark on the far side, and with a small white highlight.

![Step 2: Phong lighting](./assets/project_step2_phong.png)


## Step 3: More objects and a floor plane

### Approach
**Several spheres.** The scene now has three spheres with different colors, sizes and shininess: red (32), green (8, a wide soft highlight) and blue (128, a small sharp highlight). This shows the effect of the Phong exponent side by side.

**Ray-plane intersection.** The floor is the infinite plane $y = h$ with $h = -1$, so the red sphere (center $y = 0$, radius 1) rests on it. A point on the ray has height $O_y + t D_y$. Setting it equal to $h$ gives:

$$t = \frac{h - O_y}{D_y}$$

If $D_y \approx 0$, the ray is parallel to the floor and never hits it. If $t < 0$, the floor is behind the camera. The floor's normal is always $(0, 1, 0)$.

**Checkerboard.** To show the floor's perspective, I color it as a checkerboard of 1×1 squares. For a hit point $P$, I compute $i_x = \lfloor P_x \rfloor$ and $i_z = \lfloor P_z \rfloor$. If $i_x + i_z$ is even, the square is light, otherwise dark. I use `& 1` instead of `% 2` because in C++ `-3 % 2` is `-1`, which would break the pattern for negative coordinates.

**Code structure.** I added a `HitInfo` struct (distance, point, normal, color, shininess) and split the tracing into:
- `find_closest_hit()`: tests the ray against all spheres and the floor, and keeps the smallest $t$.
- `shade()`: the Phong lighting from step 2, now reading from `HitInfo`, so it works for any kind of object.
- `trace()`: calls the two above, or returns the sky color.

### Result
Three spheres stand on a checkerboard floor that stretches to the horizon.

![Step 3: spheres and floor](./assets/project_step3_scene.png)

**Observation: aliasing.** Far away, the checkerboard turns into a noisy, wavy pattern (moiré). The squares become smaller than a pixel there, and since each pixel samples the scene with a single ray, it "randomly" lands on a light or dark square. This is the same aliasing problem as the jagged lines in hw1. The usual fix is to shoot several rays per pixel and average them (supersampling).

**Missing yet:** the spheres seem to float, because there are no shadows. That's the next step.

## Step 4: Hard shadows

### Approach
In step 3 the spheres seemed to float, because every point facing the light was lit, even if another object stood in the way. Ray tracing handles shadows naturally: to know whether a point can "see" the light, I shoot a second ray from that point towards the light. This is called a **shadow ray**.

For a hit point $P$ with normal $N$ and light position $L_{pos}$:

1. $d = |L_{pos} - P|$ is the distance to the light.
2. The shadow ray starts at $P + \varepsilon N$ and goes in the direction $\frac{L_{pos} - P}{d}$.
3. I reuse `find_closest_hit()` from step 3. If the ray hits any object with $t < d$, that object is between the point and the light, so the point is **in shadow**.
4. A point in shadow gets only the ambient term. The diffuse and specular terms need direct light, so they are skipped.

**Why the small offset $\varepsilon$?** Because of floating-point rounding, the computed hit point can end up slightly *inside* the surface. A shadow ray starting there would immediately hit the same surface and wrongly mark the point as shadowed. That creates random black dots, known as **shadow acne**. Moving the start point $\varepsilon = 0.001$ along the normal avoids this.

**Why check $t < d$?** An object *behind* the light, farther away than $d$, must not cast a shadow.

**Rasterizer comparison.** My hw5 rasterizer has no shadows at all. A triangle is shaded only with its own normal and the light position, and it doesn't know about the other triangles. Adding shadows to a rasterizer needs an extra technique such as a shadow map, which renders the scene a second time from the light's point of view. In the ray tracer it's just one more ray per pixel, using the intersection code I already had.

**Cost.** Every pixel that hits an object now traces 2 rays instead of 1, and each ray is tested against every object.

### Result
Each sphere now casts a dark shadow on the floor, away from the light, which sits up and to the left. The spheres look like they stand on the floor. The shadows have sharp edges ("hard shadows") because the light is a single point.

![Step 4: shadows](./assets/project_step4_shadows.png)

## Step 5: Reflections (recursive ray tracing)

### Approach
Every surface now has a **reflectivity** $k \in [0, 1]$, where 0 means not a mirror and 1 means a perfect mirror. I chose: green 0 (matte), red 0.4, blue 0.7 (almost a mirror ball) and the floor 0.3 (like polished tiles).

When a ray hits a reflective surface, I compute the **reflected direction** by mirroring the incoming direction $D$ around the normal $N$:

$$R = D - 2(D \cdot N)N$$

(this is what `glm::reflect` does). Then I trace a **new ray** from the hit point in direction $R$, to find out what the mirror "sees". The final color blends the surface's own lit color with the reflected color:

$$color = (1 - k) \cdot local + k \cdot reflected$$

**Recursion.** To get the reflected color I call `trace()` again, from inside `trace()`. The reflected ray can hit another mirror, which shoots another reflected ray, and so on. This is why ray tracing is called a *recursive* algorithm.

**Stopping the recursion.** Two mirrors facing each other would bounce a ray forever. So `trace()` has a `depth` parameter. It starts at `MAX_DEPTH = 3` and goes down by 1 at each bounce. At depth 0, I return only the local color. The recursion also stops early on surfaces with $k = 0$, which saves time.

**Offset again.** Like the shadow ray in step 4, the reflected ray starts at $P + \varepsilon N$, so it doesn't hit the surface it starts from.

**Rasterizer comparison.** A rasterizer draws each triangle independently, so it can't show other objects inside a mirror. Games fake this with tricks such as environment maps or screen-space reflections. In a ray tracer, correct reflections (even reflections of reflections) come from just one extra recursive call.

**Cost.** In the worst case, one pixel now traces up to $1 + 3 = 4$ "camera/reflection" rays, plus one shadow ray per hit. It's still fast enough for this small scene at `pixel_size = 2`.

### Result
The floor reflects the spheres upside-down. The blue sphere works like a mirror ball and shows the floor, the sky and the red sphere. The red sphere also shows a dimmer reflection of the blue one. The green sphere has reflectivity 0, so it stays matte, for comparison.

![Step 5: reflections](./assets/project_step5_reflections.png)

## Step 6: Interactive controls

### Approach
Until now, every scene value was a constant in the code, so changing anything meant recompiling. In this step I connected the ray tracer to MicroUI, using the same idea as hw1 Part 5: **immediate-mode widgets don't store values themselves. They receive a pointer to my variable and change it directly.**

I grouped all the adjustable values into one struct, `RTSettings`, with a single global instance, `g_rt_settings`. It's declared `extern` in `raytracer.h`, so `main.cpp` can reach it, and defined once in `raytracer.cpp` with the starting values. A new **"Ray Tracer" window** in `main.cpp` (visible only while the Ray Tracer checkbox is ticked) binds widgets to its fields, for example:

```cpp
mu_slider(ctx, &g_rt_settings.light_x, -8.0f, 8.0f);
mu_checkbox(ctx, "Shadows", &g_rt_settings.shadows);
```

At the start of every frame, `raytrace_render()` copies these values into the scene: the light position, the camera position, and the reflectivity of the blue sphere and the floor. `shade()` and `trace()` check the Shadows and Reflections flags.

The controls are:

| Control | What it changes |
| :--- | :--- |
| Camera X / Y / Z | Where the rays start |
| Light X / Y / Z | The light position. Shadows and highlights follow it live |
| Shadows | Turns shadow rays (step 4) on or off |
| Reflections | Turns reflection rays (step 5) on or off |
| Max bounces | Recursion depth for reflections (0 to 6) |
| Blue mirror / Floor mirror | Reflectivity $k$ of the blue sphere and of the floor |
| Pixel size | 1 = one ray per pixel (best quality), up to 8 = one ray per 8×8 block (fastest) |

`mu_slider` works with `float`, so Max bounces and Pixel size are stored as floats, moved in steps of 1, and converted to `int` when used. `mu_checkbox` works with `int`, so Shadows and Reflections are `int`s (0 or 1).

**Render time.** `raytrace_render()` measures its own run time with `std::chrono` and stores it in `g_rt_settings.last_frame_ms`, which the window shows as text. I used it for the measurements below.

### Result
Moving the light slider makes the shadows swing around the spheres in real time. Raising "Blue mirror" to 1 turns the blue sphere into a perfect mirror ball.

![Step 6: the Ray Tracer settings window](./assets/project_step6_ui.png)

### Measurements
Measured on my computer, Release build, window 1600×1200 (fill in from the "Render time" label):

| Setting | Render time (ms) |
| :--- | :--- |
| Pixel size 1, shadows + reflections on | ___ |
| Pixel size 2, shadows + reflections on | 71.3 |
| Pixel size 4, shadows + reflections on | ___ |
| Pixel size 2, shadows + reflections off | ___ |
| Pixel size 2, max bounces 6 | ___ |

Halving the pixel size multiplies the number of rays by 4, so the time should grow about 4×. Turning effects off removes the extra shadow and reflection rays.

## Conclusion: Ray tracing vs. my rasterizer (hw1-hw5)

| | Rasterizer (hw4-hw5) | Ray tracer (this project) |
| :--- | :--- | :--- |
| Main loop | For each **triangle**, find the pixels it covers | For each **pixel**, find the object its ray hits |
| Visibility | Z-buffer | Closest hit $t$ along the ray |
| Shapes | Triangles only, so spheres are approximations | Exact math shapes (perfectly round spheres, infinite plane) |
| Normals | Interpolated from vertices | Exact, at the hit point |
| Shadows | None (would need a shadow map) | One shadow ray per hit |
| Reflections | None (would need tricks like environment maps) | One recursive ray per bounce |
| Speed | Fast; cost grows with the number of triangles | Slower; cost grows with pixels × objects × bounces |

**What I learned.** A ray tracer is shorter and closer to how light really behaves: shadows and reflections are just more rays, using the same intersection function. The price is speed. Every ray is tested against every object, so a real scene with millions of triangles would need an acceleration structure (such as a BVH), and real-time ray tracing needs special hardware. That's why games still mostly rasterize and add ray traced effects on top.

**Possible improvements.** Anti-aliasing by shooting several rays per pixel (it would fix the moiré on the far checkerboard from step 3), soft shadows from an area light, refraction for glass spheres, and loading triangle meshes (like my hw2 OBJ loader) with ray-triangle intersection.
