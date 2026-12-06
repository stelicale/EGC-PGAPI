#include "lab_m2/Cyberpunk7022/Cyberpunk7022.hpp"
#include "lab_m2/Cyberpunk7022/Utils.hpp"

#include <iostream>
#include <vector>

#include "stb/stb_image.h"

#include "core/engine.h"
#include "core/managers/resource_path.h"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

using namespace std;
using namespace m2;

// Cyberpunk7022 Constructor & Destructor
Cyberpunk7022::Cyberpunk7022()
    : frameBuffer(nullptr), lightBuffer(nullptr), spotShadowBuffer(nullptr),
      trafficManager(nullptr), buildingManager(nullptr),
      cityEnvironment(nullptr), billboardManager(nullptr), skyboxTextureID(0) {}

Cyberpunk7022::~Cyberpunk7022() {
  delete frameBuffer;
  delete lightBuffer;
  delete spotShadowBuffer;
  delete trafficManager;
  delete buildingManager;
  delete cityEnvironment;
  delete billboardManager;

  if (skyboxTextureID) {
    glDeleteTextures(1, &skyboxTextureID);
  }
}

// Scene Initialization
void Cyberpunk7022::Init() {
  auto camera = GetSceneCamera();
  float aspect = window->props.aspectRatio;

  // Set perspective with robust zNear (0.25f) and large zFar (3000.0f)
  // Ensures crisp depth precision and full visibility of the floating island
  // and skybox
  camera->SetPerspective(60.0f, aspect, 0.25f, 3000.0f);
  camera->SetPositionAndRotation(glm::vec3(0, 18, 48),
                                 glm::quat(glm::vec3(RADIANS(-22), 0, 0)));
  camera->Update();

  // Disable default framework ground grid plane
  ToggleGroundPlane();

  // Shaders initialization
  InitShaders();

  // Meshes initialization (Masina.obj, primitives)
  InitMeshes();

  // Skybox cubemap initialization
  InitSkybox();

  // Deferred rendering framebuffers:
  // G-Buffer (nrTextures=3, hasDepth=true):
  //   [0] world position, [1] world normal, [2] albedo + emissive, + depth
  //   texture (Z-test & skybox mask)
  auto res = window->GetResolution();
  frameBuffer = new FrameBuffer();
  frameBuffer->Generate(res.x, res.y, 3, true);
  frameBuffer->SetClearColor(glm::vec4(0.0f, 0.0f, 0.0f, 0.0f));

  // Light accumulation buffer (nrTextures=1, hasDepth=false):
  //   1 color texture stores summed ambient + spotlight illumination;
  //   no depth texture needed since depth is already resolved in G-Buffer and
  //   lights blend additively
  lightBuffer = new FrameBuffer();
  lightBuffer->Generate(res.x, res.y, 1, false);

  // Reusable depth-only shadow map for nearby car spotlight headlights
  // (512x512)
  spotShadowBuffer = new FrameBuffer();
  spotShadowBuffer->Generate(512, 512, 0, true);

  // Modular Subsystems Initialization
  trafficManager = new TrafficManager();
  trafficManager->Init();

  buildingManager = new BuildingManager();
  buildingManager->Init();

  cityEnvironment = new CityEnvironment();

  billboardManager = new BillboardManager();
  billboardManager->Init(window->props.selfDir, shaders, meshes);
}

void Cyberpunk7022::InitShaders() {
  string shaderDir = PATH_JOIN(window->props.selfDir, SOURCE_PATH::M2,
                               "Cyberpunk7022", "shaders");

  // Helper: compiles, links, and registers a shader program (supports multiple
  // fragment shaders & optional GS)
  auto RegisterShader = [&](const string &name, const string &vsFile,
                            const vector<string> &fsFiles,
                            const string &gsFile = "") {
    Shader *shader = new Shader(name);
    shader->AddShader(PATH_JOIN(shaderDir, vsFile), GL_VERTEX_SHADER);
    if (!gsFile.empty()) {
      shader->AddShader(PATH_JOIN(shaderDir, gsFile), GL_GEOMETRY_SHADER);
    }
    for (const auto &fs : fsFiles) {
      shader->AddShader(PATH_JOIN(shaderDir, fs), GL_FRAGMENT_SHADER);
    }
    shader->CreateAndLink();
    shaders[name] = shader;
  };

  // Procedural skyscraper generator (Geometry Shader emits rotation surfaces,
  // roofs & windows)
  RegisterShader("BuildingProcedural", "BuildingProcedural.VS.glsl",
                 {"BuildingProcedural.FS.glsl"}, "BuildingProcedural.GS.glsl");
  // Deferred Pass 1: writes world positions, normals, and albedo+emissive into
  // the G-Buffer
  RegisterShader("GeometryPass", "GeometryPass.VS.glsl",
                 {"GeometryPass.FS.glsl"});
  // Deferred Pass 2: accumulates car spotlight cones with shared 3x3 PCF shadow
  // sampling
  RegisterShader("LightPass", "LightPass.VS.glsl",
                 {"ShadowCommon.FS.glsl", "LightPass.FS.glsl"});
  // Deferred Pass 3: fullscreen composition blending G-Buffer, light buffer,
  // and 180-deg skybox
  RegisterShader("CompositionPass", "CompositionPass.VS.glsl",
                 {"CompositionPass.FS.glsl"});
  // Direct 3D & 2D shader for offscreen billboard mini-scenes
  RegisterShader("BillboardContent", "BillboardContent.VS.glsl",
                 {"BillboardContent.FS.glsl"});
  // Depth-only shadow pass for the showcase car billboard mini-scene
  RegisterShader("ShadowDepthPass", "ShadowDepthPass.VS.glsl",
                 {"ShadowDepthPass.FS.glsl"});
  // Blinn-Phong + shared PCF shadow receiver for the showcase car billboard
  // mini-scene
  RegisterShader("ShadowReceiverPass", "ShadowReceiverPass.VS.glsl",
                 {"ShadowCommon.FS.glsl", "ShadowReceiverPass.FS.glsl"});
  // Depth-only shadow pass for standard city meshes (cars and billboards)
  RegisterShader("CityShadowDepth", "CityShadowDepth.VS.glsl",
                 {"CityShadowDepth.FS.glsl"});
  // Depth-only shadow pass for Geometry Shader procedural buildings
  RegisterShader("BuildingShadowDepth", "BuildingProcedural.VS.glsl",
                 {"ShadowDepthPass.FS.glsl"}, "BuildingProcedural.GS.glsl");
}

void Cyberpunk7022::InitMeshes() {
  // Load the sci-fi hover car model and basic geometric primitives (with
  // materials disabled)
  string carDir =
      PATH_JOIN(window->props.selfDir, RESOURCE_PATH::MODELS, "masina");
  string primDir =
      PATH_JOIN(window->props.selfDir, RESOURCE_PATH::MODELS, "primitives");

  meshes["masina"] = Utils::LoadObjMesh("masina", carDir, "Masina.obj");
  meshes["box"] = Utils::LoadObjMesh("box", primDir, "box.obj");
  meshes["sphere"] = Utils::LoadObjMesh("sphere", primDir, "sphere.obj");
  meshes["quad"] = Utils::LoadObjMesh("quad", primDir, "quad.obj");
  meshes["plane"] = Utils::LoadObjMesh("plane", primDir, "plane50.obj");
}

void Cyberpunk7022::InitSkybox() {
  // Search candidates to locate skybox textures across different execution
  // contexts
  vector<string> candidates = {
      PATH_JOIN(window->props.selfDir, RESOURCE_PATH::TEXTURES, "sky_17_2k"),
      PATH_JOIN(window->props.selfDir, RESOURCE_PATH::TEXTURES, "sky_17_2k",
                "sky_17_cubemap_2k"),
      PATH_JOIN(RESOURCE_PATH::TEXTURES, "sky_17_2k"),
      PATH_JOIN(RESOURCE_PATH::TEXTURES, "sky_17_2k", "sky_17_cubemap_2k"),
      "assets/textures/sky_17_2k",
      "assets/textures/sky_17_2k/sky_17_cubemap_2k"};

  string foundDir = "";
  for (const auto &dir : candidates) {
    string testFile = PATH_JOIN(dir, "px.png");
    FILE *f = fopen(testFile.c_str(), "rb");
    if (f) {
      fclose(f);
      foundDir = dir;
      break;
    }
  }

  if (foundDir.empty()) {
    cout << "[ERROR] Cyberpunk7022: Skybox directory 'sky_17_2k' could not be "
            "found!"
         << endl;
    return;
  }

  skyboxTextureID = UploadCubeMapTexture(
      PATH_JOIN(foundDir, "px.png"), PATH_JOIN(foundDir, "py.png"),
      PATH_JOIN(foundDir, "pz.png"), PATH_JOIN(foundDir, "nx.png"),
      PATH_JOIN(foundDir, "ny.png"), PATH_JOIN(foundDir, "nz.png"));
}

void Cyberpunk7022::FrameStart() {}

void Cyberpunk7022::Update(float deltaTimeSeconds) {
  // Update traffic simulation along spline routes
  trafficManager->Update(deltaTimeSeconds);

  // Render billboard mini-scenes into FBOs
  RenderBillboardScenes(deltaTimeSeconds);

  // Deferred Rendering: Pass 1 - Geometry Pass (into G-Buffer)
  RenderGeometryPass();

  // Deferred Rendering: Pass 2 - Lighting Pass (spotlights + headlight shadow
  // maps)
  RenderLightingPass();

  // Deferred Rendering: Pass 3 - Composition Pass (fullscreen quad into default
  // framebuffer)
  RenderCompositionPass();
}

void Cyberpunk7022::FrameEnd() {}

void Cyberpunk7022::RenderBillboardScenes(float deltaTimeSeconds) {
  auto res = window->GetResolution();
  billboardManager->RenderScenes(deltaTimeSeconds, shaders, meshes);
  glViewport(0, 0, res.x, res.y);
}

// Helper: Renders shadow-casting city objects into the bound depth FBO.
// Optional cullOrigin + cullRadius skips distant objects outside a spotlight's
// range.
void Cyberpunk7022::RenderShadowCasters(const glm::mat4 &lightView,
                                        const glm::mat4 &lightProj,
                                        const glm::vec3 *cullOrigin,
                                        float cullRadius) {
  // Procedural Skyscraper Buildings (Geometry Shader emits 3D walls & roofs)
  buildingManager->RenderBuildings(shaders["BuildingShadowDepth"], lightView,
                                   lightProj, cullOrigin, cullRadius);

  // Dynamic Sci-Fi Hover Cars
  trafficManager->RenderCars(shaders["CityShadowDepth"], meshes, lightView,
                             lightProj, cullOrigin, cullRadius);

  // In-world Billboards (support poles and backing casings; emissive screens
  // skipped in depth pass)
  billboardManager->RenderBillboards(shaders["CityShadowDepth"], meshes,
                                     lightView, lightProj, cullOrigin,
                                     cullRadius);
}

void Cyberpunk7022::RenderGeometryPass() {
  frameBuffer->Bind();

  auto res = window->GetResolution();
  glViewport(0, 0, res.x, res.y);

  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);

  auto camera = GetSceneCamera();
  glm::mat4 view = camera->GetViewMatrix();
  glm::mat4 proj = camera->GetProjectionMatrix();

  // Floating island terrain, cliff walls, and black roads
  cityEnvironment->RenderRoadsAndGround(shaders["GeometryPass"], meshes, view,
                                        proj, trafficManager->GetRoutes()[2]);

  // Procedural Skyscraper Buildings (Geometry Shader)
  buildingManager->RenderBuildings(shaders["BuildingProcedural"], view, proj);

  // Sci-Fi Hover Cars
  trafficManager->RenderCars(shaders["GeometryPass"], meshes, view, proj);

  // In-world Billboards (support poles, backing casings & active screens)
  billboardManager->RenderBillboards(shaders["GeometryPass"], meshes, view,
                                     proj);
}

// Deferred Rendering: Pass 2 - Lighting Pass (Spotlights + Shadow Mapping)
void Cyberpunk7022::RenderLightingPass() {
  // Uniform weak ambient light clear color keeping all city geometry subtly
  // illuminated
  glm::vec3 ambientNight(0.20f, 0.22f, 0.26f);
  lightBuffer->SetClearColor(glm::vec4(ambientNight, 1.0f));
  lightBuffer->Bind();

  auto res = window->GetResolution();
  glViewport(0, 0, res.x, res.y);

  Shader *shader = shaders["LightPass"];

  // Cache all uniform locations once per frame before entering the per-car loop
  GLint locTexPos = shader->GetUniformLocation("texture_position");
  GLint locTexNorm = shader->GetUniformLocation("texture_normal");
  GLint locTexSpotShadow = shader->GetUniformLocation("texture_spot_shadow");
  GLint locLightPos = shader->GetUniformLocation("light_position");
  GLint locLightDir = shader->GetUniformLocation("light_direction");
  GLint locLightCol = shader->GetUniformLocation("light_color");
  GLint locLightRad = shader->GetUniformLocation("light_radius");
  GLint locCutoff = shader->GetUniformLocation("cutoff_angle");
  GLint locUseSpotShadow = shader->GetUniformLocation("use_spot_shadow");
  GLint locSpotLightSpace = shader->GetUniformLocation("spot_light_space");

  // Helper lambda to configure OpenGL state and texture units for additive
  // deferred lighting
  auto BindDeferredLightingState = [&]() {
    lightBuffer->Bind(false);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);

    // Each headlight is drawn as an invisible bounding sphere covering its
    // screen area. Cull front faces (keep only back faces) so each headlight
    // runs the shader once per pixel and keeps working even when the camera is
    // inside that sphere
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);

    shader->Use();

    frameBuffer->BindTexture(0, GL_TEXTURE0);
    frameBuffer->BindTexture(1, GL_TEXTURE1);
    spotShadowBuffer->BindDepthTexture(GL_TEXTURE2);

    glUniform1i(locTexPos, 0);
    glUniform1i(locTexNorm, 1);
    glUniform1i(locTexSpotShadow, 2);
  };

  BindDeferredLightingState();

  auto camera = GetSceneCamera();
  glm::vec3 eyePos = camera->m_transform->GetWorldPosition();
  glUniform3fv(shader->GetUniformLocation("eye_position"), 1,
               glm::value_ptr(eyePos));
  glUniformMatrix4fv(shader->loc_view_matrix, 1, GL_FALSE,
                     glm::value_ptr(camera->GetViewMatrix()));
  glUniformMatrix4fv(shader->loc_projection_matrix, 1, GL_FALSE,
                     glm::value_ptr(camera->GetProjectionMatrix()));
  glUniform2i(shader->GetUniformLocation("resolution"), res.x, res.y);

  Mesh *sphereMesh = meshes["sphere"];

  // Render spotlight cones for all visible car headlights
  const auto &cars = trafficManager->GetCars();
  for (const auto &car : cars) {
    // Skip headlights for cars that have exited the map boundary
    if (!car.isVisible) {
      continue;
    }

    glm::vec3 forward = car.currentDirection;
    glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0, 1, 0)));
    // Slightly downward tilt (-0.12f) so headlight beams illuminate the road
    // ahead
    glm::vec3 lightDir =
        glm::normalize(forward + glm::vec3(0.0f, -0.12f, 0.0f));

    float lightRadius =
        20.0f; // Shorter headlight beam (~2-3 car lengths ahead)
    float spotCutoff =
        glm::radians(30.0f); // Sleek, focused spotlight beam angle

    // Compute dynamic spotlight shadow map only for cars near the camera
    float distToCam = glm::distance(car.currentPosition, eyePos);
    bool useSpotShadow = (distToCam < 85.0f);
    glm::mat4 spotLightSpace(1.0f);

    // false means no shadow from the car's own headlights (performance
    // optimization)
    if (useSpotShadow) {
      // Place shadow camera just in front of the car bumper so the car never
      // self-shadows its beams
      glm::vec3 shadowOrigin =
          car.currentPosition + forward * 1.60f + glm::vec3(0.0f, 0.35f, 0.0f);
      glm::mat4 spotView = glm::lookAt(shadowOrigin, shadowOrigin + lightDir,
                                       glm::vec3(0.0f, 1.0f, 0.0f));
      glm::mat4 spotProj = glm::perspective(glm::radians(80.0f), 1.0f, 0.55f,
                                            lightRadius + 2.0f);
      spotLightSpace = spotProj * spotView;

      // Enable depth writing (glDepthMask) before glClear(GL_DEPTH_BUFFER_BIT)
      // If glDepthMask is GL_FALSE from the deferred lighting pass, glClear
      // ignores the depth buffer!
      spotShadowBuffer->Bind(false);
      glEnable(GL_DEPTH_TEST);
      glDepthMask(GL_TRUE);
      glDisable(GL_BLEND);
      glDisable(GL_CULL_FACE);
      glClear(GL_DEPTH_BUFFER_BIT);

      // Cull shadow casters beyond lightRadius + 10m margin
      RenderShadowCasters(spotView, spotProj, &shadowOrigin,
                          lightRadius + 10.0f);

      // Restore deferred lighting state & re-bind LightPass shader
      BindDeferredLightingState();
    }

    glUniform1i(locUseSpotShadow, useSpotShadow ? 1 : 0);
    glUniformMatrix4fv(locSpotLightSpace, 1, GL_FALSE,
                       glm::value_ptr(spotLightSpace));

    for (float side : {-0.35f, 0.35f}) {
      glm::vec3 bulbPos = car.currentPosition + forward * 1.45f + right * side +
                          glm::vec3(0, 0.14f, 0);

      glUniform3fv(locLightPos, 1, glm::value_ptr(bulbPos));
      glUniform3fv(locLightDir, 1, glm::value_ptr(lightDir));
      glUniform3fv(locLightCol, 1, glm::value_ptr(car.carColor));
      glUniform1f(locLightRad, lightRadius);
      glUniform1f(locCutoff, spotCutoff);

      // Bounding light volume enclosing the spotlight cone (doubled radius like
      // in Lab 2)
      glm::mat4 model = glm::translate(glm::mat4(1), bulbPos);
      model = glm::scale(model, glm::vec3(2.0f * lightRadius));
      glUniformMatrix4fv(shader->loc_model_matrix, 1, GL_FALSE,
                         glm::value_ptr(model));

      sphereMesh->Render();
    }
  }

  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

// Deferred Rendering: Pass 3 - Composition Pass (Skybox & Shading)
void Cyberpunk7022::RenderCompositionPass() {
  FrameBuffer::BindDefault();

  auto res = window->GetResolution();
  glViewport(0, 0, res.x, res.y);

  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable(GL_DEPTH_TEST);

  Shader *shader = shaders["CompositionPass"];
  shader->Use();

  // Bind active composition textures:
  // 0: texture_position | 1: texture_color (albedo + emissive)
  // 2: texture_depth    | 3: texture_light (accumulated lighting) | 4:
  // texture_cubemap (skybox)
  frameBuffer->BindTexture(0, GL_TEXTURE0);
  frameBuffer->BindTexture(2, GL_TEXTURE1);
  frameBuffer->BindDepthTexture(GL_TEXTURE2);
  lightBuffer->BindTexture(0, GL_TEXTURE3);

  glActiveTexture(GL_TEXTURE4);
  glBindTexture(GL_TEXTURE_CUBE_MAP, skyboxTextureID);

  glUniform1i(shader->GetUniformLocation("texture_position"), 0);
  glUniform1i(shader->GetUniformLocation("texture_color"), 1);
  glUniform1i(shader->GetUniformLocation("texture_depth"), 2);
  glUniform1i(shader->GetUniformLocation("texture_light"), 3);
  glUniform1i(shader->GetUniformLocation("texture_cubemap"), 4);

  auto camera = GetSceneCamera();
  glm::mat4 invView = glm::inverse(camera->GetViewMatrix());
  glm::mat4 invProj = glm::inverse(camera->GetProjectionMatrix());
  glUniformMatrix4fv(shader->GetUniformLocation("inv_view_matrix"), 1, GL_FALSE,
                     glm::value_ptr(invView));
  glUniformMatrix4fv(shader->GetUniformLocation("inv_projection_matrix"), 1,
                     GL_FALSE, glm::value_ptr(invProj));

  // Draw fullscreen NDC quad ([-1, 1] x [-1, 1]) so CompositionPass.FS runs per pixel
  // to composite G-Buffer, lighting, and skybox onto the window (quad is also reused for billboards)
  glUniformMatrix4fv(shader->loc_model_matrix, 1, GL_FALSE,
                     glm::value_ptr(glm::mat4(1.0f)));
  meshes["quad"]->Render();

  glEnable(GL_DEPTH_TEST);
}

// Skybox Cubemap Texture Loader (loops over all 6 OpenGL cubemap face targets)
unsigned int
Cyberpunk7022::UploadCubeMapTexture(const string &pos_x, const string &pos_y,
                                    const string &pos_z, const string &neg_x,
                                    const string &neg_y, const string &neg_z) {
  // Ordered to match GL_TEXTURE_CUBE_MAP_POSITIVE_X + i (0..5)
  const string facePaths[6] = {pos_x, neg_x, pos_y, neg_y, pos_z, neg_z};
  unsigned char *faceData[6] = {nullptr};
  int width = 0, height = 0, chn = 0;

  bool allLoaded = true;
  for (int i = 0; i < 6; ++i) {
    faceData[i] = stbi_load(facePaths[i].c_str(), &width, &height, &chn, 0);
    if (!faceData[i]) {
      cout << "[ERROR] Cyberpunk7022: Failed to load cubemap face: "
           << facePaths[i] << endl;
      allLoaded = false;
    }
  }

  if (!allLoaded) {
    for (int i = 0; i < 6; ++i) {
      if (faceData[i])
        stbi_image_free(faceData[i]);
    }
    return 0;
  }

  unsigned int textureID = 0;
  glGenTextures(1, &textureID);
  glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);
  glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

  const GLenum formats[5] = {GL_RGBA, GL_RED, GL_RG, GL_RGB, GL_RGBA};
  GLenum format = (chn >= 1 && chn <= 4) ? formats[chn] : GL_RGBA;
  GLenum internalFormat = (chn == 4) ? GL_RGBA8 : GL_RGB8;

  // Upload all 6 faces and immediately release CPU-side image memory
  for (int i = 0; i < 6; ++i) {
    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, internalFormat, width,
                 height, 0, format, GL_UNSIGNED_BYTE, faceData[i]);
    stbi_image_free(faceData[i]);
  }

  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
  return textureID;
}

void Cyberpunk7022::OnInputUpdate(float deltaTime, int mods) {}

void Cyberpunk7022::OnKeyPress(int key, int mods) {}

void Cyberpunk7022::OnKeyRelease(int key, int mods) {}
void Cyberpunk7022::OnMouseMove(int mouseX, int mouseY, int deltaX,
                                int deltaY) {}
void Cyberpunk7022::OnMouseBtnPress(int mouseX, int mouseY, int button,
                                    int mods) {}
void Cyberpunk7022::OnMouseBtnRelease(int mouseX, int mouseY, int button,
                                      int mods) {}
void Cyberpunk7022::OnMouseScroll(int mouseX, int mouseY, int offsetX,
                                  int offsetY) {}

void Cyberpunk7022::OnWindowResize(int width, int height) {
  if (frameBuffer)
    frameBuffer->Resize(width, height);
  if (lightBuffer)
    lightBuffer->Resize(width, height);

  if (height > 0) {
    float aspect = static_cast<float>(width) / static_cast<float>(height);
    GetSceneCamera()->SetPerspective(60.0f, aspect, 0.25f, 3000.0f);
  }
}
