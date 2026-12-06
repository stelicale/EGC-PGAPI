# Cyberpunk 7022

An interactive OpenGL 3.3 / C++ procedural 3D cyberpunk metropolis built on top of `gfx-framework`. The project combines Geometry Shader procedural skyscraper synthesis, a 3-pass Deferred Shading pipeline with spotlight headlights and dynamic shadow mapping, spline-based multi-lane traffic with smooth intersection turns, multi-FBO offscreen billboard mini-scenes, and a seamless cubemap skybox.

---

## Project Architecture

The scene is organized into focused, single-responsibility modules under `src/lab_m2/Cyberpunk7022/`:

| Module | Responsibility |
| :--- | :--- |
| `Cyberpunk7022.{hpp,cpp}` | Scene coordinator orchestrating initialization, the 3-pass Deferred Shading pipeline, per-car spotlight shadow passes, and skybox loading. |
| `BuildingManager.{hpp,cpp}` | Stores parameters for 24 non-overlapping skyscrapers and renders them via `glDrawElementsInstanced` from a single 2-vertex vertical `GL_LINES` primitive. |
| `CityEnvironment.{hpp,cpp}` | Renders the 140x140 m ground platform, 4-lane main avenues, secondary streets, and a continuous 180-segment quad-strip mesh for the circular ring boulevard. |
| `TrafficManager.{hpp,cpp}` | Manages 13 directed routes, Catmull-Rom spline sampling, automatic intersection transition graphs, cubic Bezier smooth turns, and 39 hover vehicles. |
| `BillboardManager.{hpp,cpp}` | Manages 24 in-world billboards and renders 3 distinct offscreen mini-scenes into dedicated FrameBuffer Objects (FBOs). |
| `Utils.{hpp,cpp}` | Shared templated cubic Bezier math (`EvalCubicBezier`, `EvalCubicBezierDeriv`), grid index stitching (`AppendGridIndices`), procedural 2D mesh builders, and asset loaders. |

---

## Key Technical Approaches

### 1. Procedural Skyscrapers in Geometry Shader
Skyscrapers are generated entirely on the GPU in `shaders/BuildingProcedural.GS.glsl` using rotational sweeping around the vertical `Oy` axis:

- **Instanced Generation**: The CPU submits one minimal 2-point vertical line (`(0, 0, 0) -> (0, 1, 0)`) per building using `glDrawElementsInstanced(..., b.numSlices)`. Each instance (`gl_InstanceID`) emits one angular wedge spanning `[a0, a1]` across `NUM_LEVELS = 12` vertical samples.
- **3 Distinct Architectural Profiles (`getProfile`)**: All profiles combine 4-point cubic Bezier curves (`bezier4`) with straight line segments (`mix`):
  - **Type 0 (Observation Tower)**: Slender vertical stem, cantilevered flare, curved Bezier observation bulb, and a flat roof cap.
  - **Type 1 (Hourglass Tower)**: Wide base narrowing to a curved waist and flaring into an upper deck, closed by a rounded dome cap.
  - **Type 2 (Tapered Bullet Tower)**: Broad base (`r = 3.20`) tapering smoothly to a narrower top (`r = 0.95`), closed by a rounded dome cap.
- **Tangent-Matched Roof Caps**: Buildings use 2 roof styles (flat for Type 0; rounded 3-ring spherical cap domes for Types 1 and 2). For domed roofs, the Geometry Shader computes the inward slope angle `alpha0 = clamp(atan(dr, dy), 0.25, 0.95)` of the top wall segment and sweeps the spherical cap from `alpha0` to `PI / 2` so the roof continues the wall trajectory seamlessly without an upward crease.
- **Hardware Vertex Budget**: With 14 output float components per vertex (`gl_Position`, `g_world_pos`, `g_world_norm`, `g_color`), the OpenGL 3.3 limit (`1024` output components) allows at most 73 vertices per invocation. The shader explicitly caps `max_vertices = 72` and emits at most 71 vertices (24 wall strip + up to 7 dome cap + up to 40 window quads).
- **Procedural Facade Windows**: Windows are emitted as 4-vertex quads per facade panel using deterministic 2D hashing (`hash2D`) seeded per building (`building_seed`). Each quad is displaced `0.045 m` along the exact outward facade normal (`normalize(cross(p_tl - p_bl, p_br - p_bl))`) to prevent Z-fighting while staying flush against sloped walls. Across the 24 buildings, 4 distinct neon colors (cyan, magenta, amber, mint) are distributed uniformly (6 buildings per color, 2 per building type), blended with warm white accent windows and sinusoidal floor brightness variation.

### 2. Road Topology and Continuous-Turn Traffic Simulation
The city spans a 140x140 m grid (`[-70, +70]` on X and Z) with zero building-road overlaps:

- **Multi-Lane Street Network**:
  - **Main North-South and East-West Avenues**: 9.6 m wide, each hosting 4 active traffic lanes (inner lanes at `+-1.2 m`, outer lanes at `+-3.6 m`, 2 lanes per direction).
  - **Secondary Streets**: 4 perimeter streets at `x = +-26 m` and `z = +-26 m` (5.0 m wide).
  - **Curved Ring Boulevard (`routes[2]`)**: Closed circular loop (`R = 48.0 m`, 24 uniform waypoints, 5.6 m wide). `CityEnvironment::BuildCurvedRoadMesh` samples `routes[2]` at 180 intervals and builds one continuous shared-vertex quad strip with strict `(0, 1, 0)` upward normals so intersection lighting matches the perpendicular straight roads identically and zero wedge gaps appear on curves.
- **Catmull-Rom Spline Sampling (`Route::Sample`)**: Evaluates world position and analytical unit tangent along both closed loops (modulo wrapping) and open edge-to-edge streets (linearly extrapolated ghost endpoints for constant speed up to the `+-72 m` route bounds).
- **Automatic Smooth Intersection Turns (`InitTransitions` and `Update`)**:
  - At startup, `TrafficManager::InitTransitions()` computes every geometric intersection between perpendicular straight lanes (90-degree turns, `turnDist = 3.0 m`) and between straight lanes and the circular ring (57 to 90-degree merges, `turnDist = 4.5 m`), rejecting sharp turns (`dot(dirFrom, dirTo) < -0.25`).
  - When a vehicle crosses a transition trigger (`CrossedParameter`), it probabilistically leaves its lane along a C1-continuous cubic Bezier arc (`turnP0..turnP3`) whose handles (`handle = 0.55 * turnDist`) approximate a smooth circular arc matching both incoming and outgoing tangents.
- **Uniform Constant Velocity**: All 39 vehicles (`Masina.obj`, 3 per route across 13 routes, keeping at least 35 visible within `[-69, +69]` at all times) travel at a fixed `10.5 m/s` and constant ride height `Y = 0.45 m`. Straight and circular routes advance by `(speed * dt) / route.length`, while Bezier turns use 2nd-order midpoint integration divided by `||B'(t)||` so speed stays constant through every turn. Frame delta time is capped at `0.05 s` to prevent skipping intersections during window drags or pauses.

### 3. 3-Pass Deferred Rendering and Dynamic Headlight Shadows
All city geometry is shaded through a 3-pass Deferred Rendering pipeline in `Cyberpunk7022`:

1. **Pass 1 - Geometry Pass (`frameBuffer`, 3 color targets + depth)**:
   - Renders roads, procedural skyscrapers (`BuildingProcedural`), vehicles, and billboards (`GeometryPass`) into a 32-bit float G-Buffer storing:
     - Attachment `0`: World-space position (`XYZ`) and foreground mask (`W = 1.0`).
     - Attachment `1`: Normalized world-space normal (`XYZ`).
     - Attachment `2`: Albedo (`RGB`) and emissive factor (`A`: `0.0` for lit surfaces, `1.0` for neon windows and billboard screens).
2. **Pass 2 - Lighting Pass (`lightBuffer`, 1 color target, no depth)**:
   - Clears `lightBuffer` with a subtle ambient night color `(0.20, 0.22, 0.26)`, then switches to additive blending (`GL_ONE, GL_ONE`) with depth testing disabled and front-face culling (`GL_FRONT`) on bounding spheres enclosing each spotlight volume.
   - Each visible car emits two front spotlight headlights matching its body color (`car.carColor`), angled slightly downward (`-0.12` on Y) with a `20.0 m` reach and `30-degree` cutoff cone. `shaders/LightPass.FS.glsl` evaluates Blinn-Phong diffuse/specular illumination with quadratic spotlight cone and distance attenuation.
   - **Dynamic Headlight Shadow Mapping**: For vehicles within `85 m` of the camera, a single reusable `512x512` depth-only FBO (`spotShadowBuffer`) is cleared (with `glDepthMask(GL_TRUE)` explicitly enabled beforehand) and populated from the car's bumper perspective using `BuildingShadowDepth` and `CityShadowDepth`. Distance culling (`lightRadius + 10 m`) skips distant shadow casters, and `BillboardManager::RenderBillboards` skips textured screen quads during depth-only passes (`locUseTex == -1`).
3. **Pass 3 - Composition Pass (Default Framebuffer)**:
   - Renders a fullscreen NDC quad (`[-1, 1] x [-1, 1]`) with `CompositionPass.FS.glsl`.
   - Pixels with `depth >= 0.999` or `world_pos.w == 0.0` reconstruct world-space view rays via `inv_projection_matrix` and `inv_view_matrix`, rotate 180 degrees around `Oy`, and sample the seamless `sky_17_2k` cubemap (`GL_TEXTURE_CUBE_MAP_SEAMLESS`, trilinear mipmapping).
   - Foreground pixels combine G-Buffer albedo with accumulated lighting from `lightBuffer`, mixing toward unlit self-illumination via the alpha `emissive` channel.

### 4. Offscreen Billboard Mini-Scenes
`BillboardManager` places 24 billboards around the city facing approximately toward the origin using strictly 90-degree rotations, displaying 3 distinct offscreen FBO scenes:

- **Scene 1 - Dynamic 3D Showcase (`fboCar`, 1024x1024)**: Renders `Masina.obj` rotating slowly on a pedestal with custom rounded-corner front and rear license plates (`Utils::CreateRoundedRectMesh` + `plate.jpg`, with automatic portrait/EXIF UV detection). The offscreen camera follows a circular path in `xOz` combined with a sinusoidal oscillation on `Oy`.
- **Scene 2 - Static 3D Procedural Scene (`fboProc` + `fboProcShadow`, 1024x1024)**: Contains 3 procedural meshes generated with analytical normals (a cubic Bezier surface-of-revolution trophy, a cubic Bezier surface-of-translation arch, and a parametric torus orbit ring) lit by directional Blinn-Phong shading and 3x3 PCF shadow mapping (`ShadowDepthPass` + `ShadowReceiverPass`). Because the scene is static, `sceneProcRendered` caches it after the first render at zero per-frame cost.
- **Scene 3 - Aspect-Adaptive 2D Animated Scene (`canvases2D[3]`)**: Maintains 3 high-resolution 2K FBOs matching Wide (`2048x1024`), Square (`2048x2048`), and Tall (`1024x2048`) billboard shapes. At initialization (`InitScene2D`), 5 concentric C1-continuous closed Bezier loops and the outer border frame are pre-baked into static meshes (`Utils::CreateRibbon2DMesh`, `Utils::CreateBorder2DMesh`), reducing runtime rendering to 11 draw calls per canvas (1 border + 5 tracks + 5 animated circles).
- **Aspect-Ratio Preservation (`uvScale`)**: For square 1:1 3D FBO textures (Scenes 1 and 2) mapped onto non-square billboards (`6x3` wide or `2.5x5` tall), `GeometryPass.FS.glsl` applies centered UV cropping `(frag_uv - 0.5) * uv_scale + 0.5` to fill the screen without stretching.

### 5. Shared GLSL Shadow Utility
To eliminate duplicated shadow-filtering logic across shaders, `shaders/ShadowCommon.FS.glsl` defines the reusable function `sampleShadowPCF(shadowMap, fragPosLightSpace, normal, lightDir, maxBias, minBias)`, which handles perspective division, frustum bounds checking, adaptive slope bias, and 3x3 Percentage Closer Filtering. It is compiled and linked directly into both `LightPass` and `ShadowReceiverPass` via `Cyberpunk7022::InitShaders()`.

---

## Shader Programs Summary

| Program Name | Stages | Purpose |
| :--- | :--- | :--- |
| `BuildingProcedural` | VS + GS + FS | Procedural skyscraper generation and G-Buffer output. |
| `GeometryPass` | VS + FS | G-Buffer output for ground, roads, cars, and textured billboards. |
| `LightPass` | VS + `ShadowCommon` + FS | Deferred spotlight cone accumulation with dynamic 3x3 PCF shadows. |
| `CompositionPass` | VS + FS | Fullscreen G-Buffer + lighting composition and cubemap skybox. |
| `BillboardContent` | VS + FS | Direct 3D and flat 2D rendering for billboard mini-scenes 1 and 3. |
| `ShadowDepthPass` | VS + FS | Directional depth map generation for Scene 2 procedural objects. |
| `ShadowReceiverPass` | VS + `ShadowCommon` + FS | Blinn-Phong + 3x3 PCF shadow receiver for Scene 2. |
| `CityShadowDepth` | VS + FS | Depth-only shadow pass for cars and billboard structures. |
| `BuildingShadowDepth` | `BuildingProcedural` VS + GS + `ShadowDepthPass` FS | Depth-only shadow pass for procedural skyscrapers. |

---

## Build and Run

1. Open the project workspace (`gfx-framework-master`) and configure CMake in `build/`.
2. Build the `GFXFramework` target (CMake automatically discovers all `.cpp`/`.hpp` files under `src/lab_m2/` via `CONFIGURE_DEPENDS`):
   ```powershell
   cmake --build build --config Debug
   ```
3. Run `build/bin/Debug/GFXFramework.exe` from its directory so the `src` and `assets` junctions resolve shaders, `Masina.obj`, `plate.jpg`, and `sky_17_2k` cubemap textures.
