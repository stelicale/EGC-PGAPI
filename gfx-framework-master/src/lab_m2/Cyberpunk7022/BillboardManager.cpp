#include "lab_m2/Cyberpunk7022/BillboardManager.hpp"
#include "lab_m2/Cyberpunk7022/Utils.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

#include "core/engine.h"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

using namespace std;
using namespace m2;

/**
 * @brief Evaluates a normalized 2D position along the closed composite Bezier loop.
 *
 * Each cubic segment spans a unit interval [i, i + 1), so an input parameter s
 * in [0, n) traverses all n segments seamlessly and wraps around when s >= n or s < 0.
 *
 * @param s Global curve parameter along the loop (unbounded; wrapped modulo segment count).
 * @return 2D point on the loop in normalized [0, 1] canvas coordinates, or (0, 0) if empty.
 */
glm::vec2 BezierLoop2D::Evaluate(float s) const {
  int n = static_cast<int>(segments.size());
  // Guard against empty loops to avoid modulo-by-zero and out-of-bounds indexing
  if (n == 0)
    return glm::vec2(0.0f);

  // Wrap s into (-n, n), then shift negative values into [0, n) for seamless looping
  s = fmod(s, static_cast<float>(n));
  if (s < 0.0f)
    s += static_cast<float>(n);

  int idx = std::min(static_cast<int>(floor(s)), n - 1);
  const auto &seg = segments[idx];

  // Fractional part (s - idx) gives local t in [0, 1] within the selected cubic Bezier segment
  return Utils::EvalCubicBezier(seg.p0, seg.p1, seg.p2, seg.p3, s - idx);
}

BillboardManager::BillboardManager()
    : fboCar(nullptr), fboProc(nullptr), fboProcShadow(nullptr),
      sceneProcRendered(false), meshRevolution(nullptr),
      meshTranslation(nullptr), meshRing(nullptr), meshCircle2D(nullptr),
      meshPlate(nullptr), plateTexture(nullptr) {
  trackColors = {
      glm::vec3(0.72f, 0.30f, 1.00f), // Electric Violet
      glm::vec3(0.00f, 0.95f, 1.00f), // Bright Neon Cyan
      glm::vec3(0.10f, 1.00f, 0.45f), // Vivid Spring Mint
      glm::vec3(1.00f, 0.85f, 0.05f), // Warm Sun Gold
      glm::vec3(1.00f, 0.15f, 0.55f)  // Hot Coral Magenta
  };
}

BillboardManager::~BillboardManager() {
  delete fboCar;
  delete fboProc;
  delete fboProcShadow;

  for (auto &c : canvases2D) {
    delete c.fbo;
    delete c.borderMesh;
    for (Mesh *m : c.trackMeshes)
      delete m;
  }

  delete meshRevolution;
  delete meshTranslation;
  delete meshRing;
  delete meshCircle2D;
  delete meshPlate;
  delete plateTexture;
}

void BillboardManager::Init(const std::string &selfDir,
                            std::unordered_map<std::string, Shader *> &shaders,
                            std::unordered_map<std::string, Mesh *> &meshes) {
  // Framebuffers for Scene 1 (Car) and Scene 2 (Procedural + Shadow Map):
  // Generate(w, h, nrTextures=1, hasDepth=true) allocates 1 color texture (the
  // rendered 2D image sampled by billboards) + 1 depth texture for 3D Z-testing
  fboCar = new FrameBuffer();
  fboCar->Generate(1024, 1024, 1, true);

  fboProc = new FrameBuffer();
  fboProc->Generate(1024, 1024, 1, true);

  // Depth-only shadow FBO (0 color attachments, 1024x1024) for Scene 2
  // directional shadow mapping
  fboProcShadow = new FrameBuffer();
  fboProcShadow->Generate(1024, 1024, 0, true);

  //Build procedural 3D meshes, car license plate, and pre-baked 2D Bezier track meshes
  InitProceduralMeshes();
  InitLicensePlate(selfDir);
  InitScene2D();
  InitBillboards();
}

void BillboardManager::InitProceduralMeshes() {
  // Surface of Revolution (Cyber Trophy / Spire with analytical Bezier normals)
  {
    const int numSlices = 32, numLevels = 24;
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;

    for (int i = 0; i < numLevels; ++i) {
      float t = static_cast<float>(i) / (numLevels - 1);
      // Evaluate 2D profile (radius, height) and its tangent derivative
      glm::vec2 prof = Utils::EvalCubicBezier(
          glm::vec2(0.95f, 0.00f), glm::vec2(0.30f, 1.10f),
          glm::vec2(0.45f, 2.40f), glm::vec2(0.85f, 3.60f), t);
      glm::vec2 dProf = Utils::EvalCubicBezierDeriv(
          glm::vec2(0.95f, 0.00f), glm::vec2(0.30f, 1.10f),
          glm::vec2(0.45f, 2.40f), glm::vec2(0.85f, 3.60f), t);

      glm::vec2 nProf = glm::normalize(glm::vec2(dProf.y, -dProf.x));

      for (int j = 0; j <= numSlices; ++j) {
        float phi =
            (static_cast<float>(j) / numSlices) * 2.0f * glm::pi<float>();
        float nx = cosf(phi), nz = sinf(phi);
        glm::vec3 pos(prof.x * nx, prof.y, prof.x * nz);
        glm::vec3 norm(nProf.x * nx, nProf.y, nProf.x * nz);
        vertices.push_back(
            VertexFormat(pos, glm::vec3(1.0f, 0.82f, 0.15f), norm));
      }
    }

    // Turn height rings x angular slices into triangles forming the solid trophy surface
    Utils::AppendGridIndices(indices, numLevels - 1, numSlices, numSlices + 1);
    meshRevolution = new Mesh("procedural_revolution");
    meshRevolution->InitFromData(vertices, indices);
    meshRevolution->UseMaterials(false);
  }

  // 2. Surface of Translation (Curved Cyber Arch extruded along Z with
  // analytical Bezier normals)
  {
    const int numU = 24, numZ = 24;
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;

    for (int i = 0; i < numU; ++i) {
      float t = static_cast<float>(i) / (numU - 1);
      glm::vec2 xy = Utils::EvalCubicBezier(
          glm::vec2(-1.6f, 0.1f), glm::vec2(-1.0f, 2.6f), glm::vec2(1.0f, 2.6f),
          glm::vec2(1.6f, 0.1f), t);
      glm::vec2 dxy = Utils::EvalCubicBezierDeriv(
          glm::vec2(-1.6f, 0.1f), glm::vec2(-1.0f, 2.6f), glm::vec2(1.0f, 2.6f),
          glm::vec2(1.6f, 0.1f), t);

      glm::vec2 nXY = glm::normalize(glm::vec2(dxy.y, -dxy.x));

      for (int j = 0; j < numZ; ++j) {
        float z = -1.4f + 2.8f * (static_cast<float>(j) / (numZ - 1));
        vertices.push_back(VertexFormat(glm::vec3(xy.x, xy.y, z),
                                        glm::vec3(0.10f, 0.95f, 1.00f),
                                        glm::vec3(nXY, 0.0f)));
      }
    }

    // Stitch curve profile steps x Z-extrusion slices into triangles forming the solid arch
    Utils::AppendGridIndices(indices, numU - 1, numZ - 1, numZ);
    meshTranslation = new Mesh("procedural_translation");
    meshTranslation->InitFromData(vertices, indices);
    meshTranslation->UseMaterials(false);
  }

  // 3. Secondary Surface of Revolution (Hovering Torus Orbit Ring)
  {
    const int numTheta = 16, numPhi = 28;
    const float majorR = 1.35f, tubeR = 0.12f, centerY = 1.85f;
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;

    for (int i = 0; i <= numTheta; ++i) {
      float theta =
          (static_cast<float>(i) / numTheta) * 2.0f * glm::pi<float>();
      float cosT = cosf(theta), sinT = sinf(theta);
      float r = majorR + tubeR * cosT;
      float y = centerY + tubeR * sinT;

      for (int j = 0; j <= numPhi; ++j) {
        float phi = (static_cast<float>(j) / numPhi) * 2.0f * glm::pi<float>();
        float cosP = cosf(phi), sinP = sinf(phi);
        glm::vec3 pos(r * cosP, y, r * sinP);
        glm::vec3 norm(cosT * cosP, sinT, cosT * sinP);
        vertices.push_back(
            VertexFormat(pos, glm::vec3(1.0f, 0.15f, 0.70f), norm));
      }
    }

    // Stitch tube cross-sections x orbit slices into triangles forming the closed torus ring
    Utils::AppendGridIndices(indices, numTheta, numPhi, numPhi + 1);
    meshRing = new Mesh("procedural_ring");
    meshRing->InitFromData(vertices, indices);
    meshRing->UseMaterials(false);
  }

  // 4. Unit 2D Circle Disk (64 segments) for animated Scene 3 circles
  meshCircle2D = Utils::CreateCircleMesh("procedural_circle_2d", 0.5f, 64);
}

void BillboardManager::InitLicensePlate(const std::string &selfDir) {
  plateTexture = Utils::LoadTexture(selfDir, "plate.jpg", GL_CLAMP_TO_EDGE);
  if (!plateTexture)
    return;

  // Detect if raw decoded pixels are still portrait (Windows EXIF Orientation=8
  // is ignored by stbi_load)
  bool isPortraitRaw = (plateTexture->GetWidth() < plateTexture->GetHeight());

  // Rounded-corner plate (~4.7:1) matching the physical metal
  // border without clipping letters
  meshPlate = Utils::CreateRoundedRectMesh("billboard_car_plate", 0.21f, 0.045f,
                                           0.0085f, 6, isPortraitRaw);
}

// Precomputes the 5 parallel non-intersecting Bezier loops and bakes static
// track ribbon + border meshes once per aspect ratio
void BillboardManager::InitScene2D() {
  // Base closed oval loop (4 smooth Bezier curves joined without sharp corners)
  vector<BezierSegment2D> baseSegments = {
      {glm::vec2(0.22f, 0.35f), glm::vec2(0.36f, 0.23f),
       glm::vec2(0.64f, 0.23f), glm::vec2(0.78f, 0.35f)},
      {glm::vec2(0.78f, 0.35f), glm::vec2(0.92f, 0.47f),
       glm::vec2(0.92f, 0.53f), glm::vec2(0.78f, 0.65f)},
      {glm::vec2(0.78f, 0.65f), glm::vec2(0.64f, 0.77f),
       glm::vec2(0.36f, 0.77f), glm::vec2(0.22f, 0.65f)},
      {glm::vec2(0.22f, 0.65f), glm::vec2(0.08f, 0.53f),
       glm::vec2(0.08f, 0.47f), glm::vec2(0.22f, 0.35f)}};

  // Scale radially from center (0.5, 0.5) to build 5 concentric parallel tracks
  // with zero intersections
  const float trackScales[5] = {0.62f, 0.78f, 0.94f, 1.10f, 1.26f};
  const glm::vec2 center(0.5f, 0.5f);

  bezierTracks.resize(5);
  for (int k = 0; k < 5; ++k) {
    float s = trackScales[k];
    bezierTracks[k].segments.resize(baseSegments.size());
    for (size_t seg = 0; seg < baseSegments.size(); ++seg) {
      bezierTracks[k].segments[seg].p0 =
          center + (baseSegments[seg].p0 - center) * s;
      bezierTracks[k].segments[seg].p1 =
          center + (baseSegments[seg].p1 - center) * s;
      bezierTracks[k].segments[seg].p2 =
          center + (baseSegments[seg].p2 - center) * s;
      bezierTracks[k].segments[seg].p3 =
          center + (baseSegments[seg].p3 - center) * s;
    }
  }

  // Create the 3 high-resolution 2K FBOs (Wide, Square, Tall) and bake static
  // borders + track ribbons
  const int dims[3][2] = {{2048, 1024}, {2048, 2048}, {1024, 2048}};
  const int numTrackSamples = 280;

  for (int idx = 0; idx < 3; ++idx) {
    Canvas2D &c = canvases2D[idx];
    c.width = dims[idx][0];
    c.height = dims[idx][1];
    c.fbo = new FrameBuffer();
    c.fbo->Generate(c.width, c.height, 1, true);

    float marginX = c.width * 0.08f;
    float marginY = c.height * 0.12f;
    float canvasW = c.width - 2.0f * marginX;
    float canvasH = c.height - 2.0f * marginY;

    float borderThickness = std::max(4.0f, std::min(canvasW, canvasH) * 0.005f);
    c.borderMesh = Utils::CreateBorder2DMesh(
        "border_2d_" + to_string(idx), static_cast<float>(c.width),
        static_cast<float>(c.height), 16.0f, borderThickness);

    float lineThickness = std::max(4.0f, std::min(canvasW, canvasH) * 0.006f);
    c.trackMeshes.resize(5);
    for (int k = 0; k < 5; ++k) {
      vector<glm::vec2> pts;
      pts.reserve(numTrackSamples);
      for (int i = 0; i < numTrackSamples; ++i) {
        float s = (static_cast<float>(i) / numTrackSamples) * 4.0f;
        glm::vec2 normPos = bezierTracks[k].Evaluate(s);
        pts.push_back(glm::vec2(marginX + normPos.x * canvasW,
                                marginY + normPos.y * canvasH));
      }
      c.trackMeshes[k] = Utils::CreateRibbon2DMesh(
          "track_2d_" + to_string(idx) + "_" + to_string(k), pts, lineThickness,
          true);
    }
  }
}

// Offscreen Scene Rendering Dispatcher
void BillboardManager::RenderScenes(
    float deltaTimeSeconds, std::unordered_map<std::string, Shader *> &shaders,
    std::unordered_map<std::string, Mesh *> &meshes) {
  // Scene 1: Dynamic 3D Car turntable with license plates
  RenderSceneCar(deltaTimeSeconds, shaders["BillboardContent"],
                 meshes["masina"], meshes["box"]);

  // Scene 2: Static 3D Procedural objects + PCF shadows -> rendered ONCE and
  // reused every frame!
  if (!sceneProcRendered) {
    RenderSceneProcedural(shaders["ShadowDepthPass"],
                          shaders["ShadowReceiverPass"], meshes["box"]);
    sceneProcRendered = true;
  }

  // Scene 3: Aspect-adaptive 2D animated Bezier scene (pre-baked static tracks
  // + 5 moving circles)
  RenderScene2D(shaders["BillboardContent"]);
}

void BillboardManager::RenderSceneCar(float deltaTimeSeconds,
                                      Shader *colorShader, Mesh *carMesh,
                                      Mesh *boxMesh) {
  fboCar->Bind();
  glViewport(0, 0, 1024, 1024);

  glClearColor(0.05f, 0.06f, 0.10f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);

  colorShader->Use();

  float t = static_cast<float>(Engine::GetElapsedTime());

  // Slow cinematic camera trajectory: circular on xOz, gentle sinusoidal on Oy
  glm::vec3 camPos(4.0f * cosf(t * 0.25f), 1.6f + 0.6f * sinf(t * 0.50f),
                   4.0f * sinf(t * 0.25f));
  glm::mat4 proj = glm::perspective(glm::radians(60.0f), 1.0f, 0.1f, 50.0f);
  glm::mat4 view =
      glm::lookAt(camPos, glm::vec3(0, 0.45f, 0), glm::vec3(0, 1, 0));

  glUniformMatrix4fv(colorShader->loc_projection_matrix, 1, GL_FALSE,
                     glm::value_ptr(proj));
  glUniformMatrix4fv(colorShader->loc_view_matrix, 1, GL_FALSE,
                     glm::value_ptr(view));

  GLint locLightPos = glGetUniformLocation(colorShader->program, "light_pos");
  GLint locEyePos = glGetUniformLocation(colorShader->program, "eye_pos");
  GLint locObjCol = glGetUniformLocation(colorShader->program, "object_color");
  GLint locFlat = glGetUniformLocation(colorShader->program, "is_flat");
  GLint locUseTex = glGetUniformLocation(colorShader->program, "use_texture");
  GLint locTex = glGetUniformLocation(colorShader->program, "u_texture");

  glUniform1i(locFlat, 0);
  glUniform1i(locUseTex, 0);
  glUniform3f(locLightPos, 0.0f, 5.0f, 0.0f);
  glUniform3fv(locEyePos, 1, glm::value_ptr(camPos));

  // Showcase car rotating slowly like a turntable with gentle hover oscillation
  {
    glm::mat4 model = glm::translate(
        glm::mat4(1), glm::vec3(0, 0.5f + 0.08f * sinf(t * 1.2f), 0));
    model =
        glm::rotate(model, t * 0.30f + glm::pi<float>(), glm::vec3(0, 1, 0));
    model = glm::scale(model, glm::vec3(1.3f));

    glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                       glm::value_ptr(model));
    glUniform3f(locObjCol, 0.95f, 0.85f, 0.15f);
    carMesh->Render();

    // Front & rear rounded-corner license plates
    if (meshPlate && plateTexture && locUseTex != -1) {
      plateTexture->BindToTextureUnit(GL_TEXTURE0); // texture is bound to the first texture unit
      glUniform1i(locTex, 0); // texture unit 0
      glUniform1i(locUseTex, 1);
      glUniform1i(locFlat, 1);

      // Front plate (flush against z = -1.00 front bumper, rotated 180 deg to
      // face forward)
      glm::mat4 frontPlate =
          glm::rotate(model * glm::translate(glm::mat4(1),
                                             glm::vec3(0.0f, -0.10f, -1.018f)),
                      glm::pi<float>(), glm::vec3(0, 1, 0));
      glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                         glm::value_ptr(frontPlate));
      meshPlate->Render();

      // Rear plate (flush against z = +1.00 rear bumper)
      glm::mat4 rearPlate =
          model * glm::translate(glm::mat4(1), glm::vec3(0.0f, -0.06f, 1.015f));
      glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                         glm::value_ptr(rearPlate));
      meshPlate->Render();

      glUniform1i(locUseTex, 0);
      glUniform1i(locFlat, 0);
    }
  }

  // Floor for the car
  glm::mat4 pedModel =
      glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, 0.05f, 0)),
                 glm::vec3(3.5f, 0.1f, 3.5f));
  glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                     glm::value_ptr(pedModel));
  glUniform3f(locObjCol, 0.15f, 0.70f, 0.90f);
  boxMesh->Render();
}

void BillboardManager::RenderSceneProcedural(Shader *shadowDepthPassShader,
                                             Shader *shadowReceiverPassShader,
                                             Mesh *boxMesh) {
  // Orthographic directional light camera for Shadow Mapping
  glm::vec3 lightPos(0.0f, 6.0f, 2.0f);
  glm::mat4 lightSpaceMatrix =
      glm::ortho(-4.0f, 4.0f, -4.0f, 4.0f, 0.5f, 16.0f) *
      glm::lookAt(lightPos, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0, 1, 0));

  // Fixed showcase camera
  glm::vec3 camPos(0.0f, 2.5f, 5.8f);
  glm::mat4 camProj = glm::perspective(glm::radians(55.0f), 1.0f, 0.1f, 50.0f);
  glm::mat4 camView =
      glm::lookAt(camPos, glm::vec3(0, 1.3f, 0), glm::vec3(0, 1, 0));

  // Scene objects trophy, orbit torus ring
  glm::mat4 modelRev =
      glm::scale(glm::translate(glm::mat4(1), glm::vec3(-1.15f, 0.0f, 0.0f)),
                 glm::vec3(0.85f));
  // Scene object translation arch
  glm::mat4 modelTrans =
      glm::scale(glm::translate(glm::mat4(1), glm::vec3(1.15f, 0.0f, 0.0f)),
                 glm::vec3(0.85f));
  glm::mat4 modelPedestal =
      glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, -0.05f, 0)),
                 glm::vec3(6.5f, 0.12f, 4.5f));

  // Shared scene objects list (reused by both depth pass and lit receiver pass)
  struct SceneObj {
    Mesh *mesh;
    glm::mat4 model;
    glm::vec3 color;
  };
  SceneObj objs[4] = {
      {meshRevolution, modelRev,
       glm::vec3(1.00f, 0.82f, 0.15f)}, // Cyber Gold Trophy
      {meshTranslation, modelTrans,
       glm::vec3(0.10f, 0.95f, 1.00f)}, // Neon Cyan Arch
      {meshRing, modelRev,
       glm::vec3(1.00f, 0.15f, 0.70f)}, // Hot Magenta Orbit Ring
      {boxMesh, modelPedestal, glm::vec3(0.22f, 0.24f, 0.30f)} // Pedestal Floor
  };

  fboProcShadow->Bind(false);
  glViewport(0, 0, 1024, 1024);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_FRONT); // Front-face culling eliminates self-shadow acne

  shadowDepthPassShader->Use();
  glUniformMatrix4fv(
      glGetUniformLocation(shadowDepthPassShader->program, "LightSpaceMatrix"),
      1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));
  for (const auto &o : objs) {
    glUniformMatrix4fv(shadowDepthPassShader->loc_model_matrix, 1, GL_FALSE,
                       glm::value_ptr(o.model));
    o.mesh->Render();
  }

  glCullFace(GL_BACK);
  glDisable(GL_CULL_FACE);

  //Blinn-Phong Lit Scene + 3x3 PCF Shadow Mapping (1024x1024) into
  // fboProc
  fboProc->Bind();
  glViewport(0, 0, 1024, 1024);
  glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST);

  shadowReceiverPassShader->Use();
  // single texture, for example GL_TEXTURE1 => 1 is the parameter used below
  fboProcShadow->BindDepthTexture(GL_TEXTURE1);
  glUniform1i(
      glGetUniformLocation(shadowReceiverPassShader->program, "shadow_map"), 1);
  glUniformMatrix4fv(shadowReceiverPassShader->loc_projection_matrix, 1,
                     GL_FALSE, glm::value_ptr(camProj));
  glUniformMatrix4fv(shadowReceiverPassShader->loc_view_matrix, 1, GL_FALSE,
                     glm::value_ptr(camView));
  glUniformMatrix4fv(glGetUniformLocation(shadowReceiverPassShader->program,
                                          "LightSpaceMatrix"),
                     1, GL_FALSE, glm::value_ptr(lightSpaceMatrix));
  glUniform3fv(
      glGetUniformLocation(shadowReceiverPassShader->program, "light_pos"), 1,
      glm::value_ptr(lightPos));
  glUniform3fv(
      glGetUniformLocation(shadowReceiverPassShader->program, "eye_pos"), 1,
      glm::value_ptr(camPos));

  GLint locColor =
      glGetUniformLocation(shadowReceiverPassShader->program, "object_color");
  for (const auto &o : objs) {
    glUniformMatrix4fv(shadowReceiverPassShader->loc_model_matrix, 1, GL_FALSE,
                       glm::value_ptr(o.model));
    glUniform3fv(locColor, 1, glm::value_ptr(o.color));
    o.mesh->Render();
  }
}

void BillboardManager::RenderScene2D(Shader *colorShader) {
  float time = static_cast<float>(Engine::GetElapsedTime());
  float s =
      fmod(time * 0.65f,
           4.0f); // Shared animation parameter along the 4-segment closed loop

  colorShader->Use();
  GLint locColor = glGetUniformLocation(colorShader->program, "object_color");
  GLint locFlat = glGetUniformLocation(colorShader->program, "is_flat");
  GLint locUseTex = glGetUniformLocation(colorShader->program, "use_texture");

  // Flat unshaded 2D rendering (pure 100% RGB intensity, alpha = 1.0)
  glUniform1i(locFlat, 1);
  glUniform1i(locUseTex, 0);
  glUniformMatrix4fv(colorShader->loc_view_matrix, 1, GL_FALSE,
                     glm::value_ptr(glm::mat4(1.0f)));

  glm::mat4 identity(1.0f);
  glm::vec3 borderCol(0.20f, 0.24f, 0.35f);

  // Render all 3 aspect-ratio 2K canvases (Wide, Square, Tall) in just 11 draw
  // calls each!
  for (const auto &c : canvases2D) {
    c.fbo->Bind();
    glViewport(0, 0, c.width, c.height);
    glClearColor(0.035f, 0.040f, 0.060f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    // Upload orthographic projection once per canvas
    glm::mat4 proj =
        glm::ortho(0.0f, static_cast<float>(c.width),
                   static_cast<float>(c.height), 0.0f, -1.0f, 1.0f);
    glUniformMatrix4fv(colorShader->loc_projection_matrix, 1, GL_FALSE,
                       glm::value_ptr(proj));

    // 1. Pre-baked outer border frame (1 draw call)
    glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                       glm::value_ptr(identity));
    glUniform3fv(locColor, 1, glm::value_ptr(borderCol));
    c.borderMesh->Render();

    // 2. Pre-baked parallel Bezier track ribbons (5 draw calls at 82%
    // intensity)
    for (int k = 0; k < 5; ++k) {
      glm::vec3 railCol = trackColors[k] * 0.82f;
      glUniform3fv(locColor, 1, glm::value_ptr(railCol));
      c.trackMeshes[k]->Render();
    }

    // 3. One animated circle per track at pure 100% intensity (5 draw calls)
    float marginX = c.width * 0.08f;
    float marginY = c.height * 0.12f;
    float canvasW = c.width - 2.0f * marginX;
    float canvasH = c.height - 2.0f * marginY;
    float baseRadius = std::max(8.0f, std::min(canvasW, canvasH) * 0.030f);

    for (int k = 0; k < 5; ++k) {
      glm::vec2 p = bezierTracks[k].Evaluate(s);
      float cx = marginX + p.x * canvasW;
      float cy = marginY + p.y * canvasH;

      glm::mat4 diskModel =
          glm::scale(glm::translate(identity, glm::vec3(cx, cy, 0.0f)),
                     glm::vec3(baseRadius * 2.0f, baseRadius * 2.0f, 1.0f));
      glUniformMatrix4fv(colorShader->loc_model_matrix, 1, GL_FALSE,
                         glm::value_ptr(diskModel));
      glUniform3fv(locColor, 1, glm::value_ptr(trackColors[k]));
      meshCircle2D->Render();
    }
  }
}

unsigned int BillboardManager::GetTextureID(int sceneId,
                                            const glm::vec2 &size) const {
  if (sceneId == 1)
    return fboCar->GetTextureID(0);
  if (sceneId == 2)
    return fboProc->GetTextureID(0);

  // Scene 3: pick Wide [0], Tall [2], or Square [1] canvas matching billboard
  // aspect ratio
  if (size.x > size.y * 1.3f)
    return canvases2D[0].fbo->GetTextureID(0);
  if (size.y > size.x * 1.3f)
    return canvases2D[2].fbo->GetTextureID(0);
  return canvases2D[1].fbo->GetTextureID(0);
}

void BillboardManager::InitBillboards() {
  // All face approximately toward the city center (0, 0) using strictly 90-degree rotations
  billboards = {
      // Inner Core (8 billboards)
      {glm::vec3(-7.5f, 0.0f, 9.0f), 6.0f, glm::radians(90.0f), glm::vec2(6.0f, 3.0f), 1},
      {glm::vec3(7.5f, 0.0f, 9.0f), 6.0f, glm::radians(-90.0f), glm::vec2(6.0f, 3.0f), 2},
      {glm::vec3(-9.0f, 0.0f, -7.5f), 6.0f, glm::radians(0.0f), glm::vec2(6.0f, 3.0f), 3},
      {glm::vec3(9.0f, 0.0f, -7.5f), 6.0f, glm::radians(0.0f), glm::vec2(6.0f, 3.0f), 3},
      {glm::vec3(-7.5f, 0.0f, 19.5f), 6.0f, glm::radians(90.0f), glm::vec2(4.0f, 4.0f), 3},
      {glm::vec3(7.5f, 0.0f, 19.5f), 6.0f, glm::radians(-90.0f), glm::vec2(4.0f, 4.0f), 1},
      {glm::vec3(-19.5f, 0.0f, -7.5f), 6.0f, glm::radians(0.0f), glm::vec2(4.0f, 4.0f), 2},
      {glm::vec3(19.5f, 0.0f, -7.5f), 6.0f, glm::radians(0.0f), glm::vec2(4.0f, 4.0f), 1},

      // Mid-Ring Blocks (8 billboards)
      {glm::vec3(-31.5f, 0.0f, 7.5f), 5.5f, glm::radians(90.0f), glm::vec2(2.5f, 5.0f), 3},
      {glm::vec3(31.5f, 0.0f, 7.5f), 5.5f, glm::radians(-90.0f), glm::vec2(2.5f, 5.0f), 1},
      {glm::vec3(-31.5f, 0.0f, -7.5f), 5.5f, glm::radians(90.0f), glm::vec2(2.5f, 5.0f), 2},
      {glm::vec3(31.5f, 0.0f, -7.5f), 5.5f, glm::radians(-90.0f), glm::vec2(2.5f, 5.0f), 3},
      {glm::vec3(7.5f, 0.0f, 31.5f), 6.0f, glm::radians(180.0f), glm::vec2(4.0f, 4.0f), 2},
      {glm::vec3(-7.5f, 0.0f, 31.5f), 6.0f, glm::radians(180.0f), glm::vec2(4.0f, 4.0f), 1},
      {glm::vec3(7.5f, 0.0f, -31.5f), 6.0f, glm::radians(0.0f), glm::vec2(4.0f, 4.0f), 3},
      {glm::vec3(-7.5f, 0.0f, -31.5f), 6.0f, glm::radians(0.0f), glm::vec2(4.0f, 4.0f), 2},

      // Outer Ring & Perimeter Corners (8 billboards)
      {glm::vec3(-53.5f, 0.0f, 8.0f), 6.0f, glm::radians(90.0f), glm::vec2(4.0f, 4.0f), 1},
      {glm::vec3(53.5f, 0.0f, -8.0f), 6.0f, glm::radians(-90.0f), glm::vec2(4.0f, 4.0f), 2},
      {glm::vec3(-8.0f, 0.0f, 53.5f), 6.0f, glm::radians(180.0f), glm::vec2(4.0f, 4.0f), 3},
      {glm::vec3(8.0f, 0.0f, -53.5f), 6.0f, glm::radians(0.0f), glm::vec2(4.0f, 4.0f), 1},
      {glm::vec3(-54.0f, 0.0f, 34.0f), 6.5f, glm::radians(90.0f), glm::vec2(6.0f, 3.0f), 3},
      {glm::vec3(54.0f, 0.0f, -34.0f), 6.5f, glm::radians(-90.0f), glm::vec2(6.0f, 3.0f), 1},
      {glm::vec3(34.0f, 0.0f, 54.0f), 6.5f, glm::radians(180.0f), glm::vec2(6.0f, 3.0f), 2},
      {glm::vec3(-34.0f, 0.0f, -54.0f), 6.5f, glm::radians(0.0f), glm::vec2(6.0f, 3.0f), 2},
  };

  for (auto &bi : billboards) {
    // uvScale.x / uvScale.y = fraction of texture width / height kept (center-cropped)
    float ar = bi.size.x / bi.size.y;
    bi.uvScale = (bi.sceneId == 3) ? glm::vec2(1.0f)
                 : (ar > 1.0f)     ? glm::vec2(1.0f, 1.0f / ar)
                                   : glm::vec2(ar, 1.0f);
  }
}

// cullOrigin - center of the car spotlight
// cullRadius - radius of the car spotlight
void BillboardManager::RenderBillboards(
    Shader *shader, const std::unordered_map<std::string, Mesh *> &meshes,
    const glm::mat4 &viewMatrix, const glm::mat4 &projMatrix,
    const glm::vec3 *cullOrigin, float cullRadius) {
  glUseProgram(shader->program);
  glUniformMatrix4fv(shader->loc_view_matrix, 1, GL_FALSE,
                     glm::value_ptr(viewMatrix));
  glUniformMatrix4fv(shader->loc_projection_matrix, 1, GL_FALSE,
                     glm::value_ptr(projMatrix));

  GLint locModel = shader->loc_model_matrix;
  GLint locColor = shader->GetUniformLocation("object_color");
  GLint locEmissive = shader->GetUniformLocation("emissive_factor");
  GLint locUseTex = shader->GetUniformLocation("use_texture");
  GLint locUVScale = shader->GetUniformLocation("uv_scale");
  GLint locUVOffset = shader->GetUniformLocation("uv_offset");
  GLint locTex = shader->GetUniformLocation("u_texture");

  Mesh *boxMesh = meshes.at("box");
  Mesh *quadMesh = meshes.at("quad");

  const glm::vec3 darkGreyStructure(0.12f, 0.12f, 0.14f);
  const glm::vec2 zeroOffset(0.0f, 0.0f);
  const float poleWidth = 0.18f;
  const float boxThickness = 0.18f;
  float cullRadiusSq = cullRadius * cullRadius;

  for (const auto &bb : billboards) {
    // For the car spotlight, skip rendering the billboard if it's outside the car spotlight radius
    if (cullOrigin) {
      glm::vec2 diff(bb.position.x - cullOrigin->x,
                     bb.position.z - cullOrigin->z);
      if (glm::dot(diff, diff) > cullRadiusSq)
        continue;
    }

    glm::mat4 baseGround =
        glm::rotate(glm::translate(glm::mat4(1), glm::vec3(bb.position.x, 0.0f,
                                                           bb.position.z)),
                    bb.rotationY, glm::vec3(0, 1, 0));

    // Support pillar terminating flush at the bottom of the screen (y =
    // poleHeight)
    glm::mat4 poleM = glm::scale(
        baseGround *
            glm::translate(glm::mat4(1),
                           glm::vec3(0.0f, bb.poleHeight * 0.5f, 0.0f)),
        glm::vec3(poleWidth, bb.poleHeight, poleWidth));
    glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(poleM));
    glUniform3fv(locColor, 1, glm::value_ptr(darkGreyStructure));
    glUniform1f(locEmissive, 0.0f);
    glUniform1i(locUseTex, 0);
    boxMesh->Render();

    // Solid opaque backing casing completely enclosing the back of the
    // display
    float yCenter = bb.poleHeight + bb.size.y * 0.5f;
    glm::mat4 screenBase =
        baseGround *
        glm::translate(glm::mat4(1), glm::vec3(0.0f, yCenter, 0.0f));
    glm::mat4 backBoxM =
        screenBase *
        glm::scale(glm::mat4(1), glm::vec3(bb.size.x + 0.04f, bb.size.y + 0.04f,
                                           boxThickness));
    glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(backBoxM));
    boxMesh->Render();

    // Draw the textured front screen only when the active shader uses textures (GeometryPass);
    // in depth-only shadow passes (CityShadowDepth, locUseTex == -1), backBoxM already casts the shadow
    if (locUseTex != -1) {
      glm::mat4 screenM = glm::scale(
          screenBase * glm::translate(
                           glm::mat4(1),
                           glm::vec3(0.0f, 0.0f, boxThickness * 0.5f + 0.003f)),
          glm::vec3(bb.size.x * 0.5f, bb.size.y * 0.5f, 1.0f));

      glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(screenM));
      glUniform3f(locColor, 1.0f, 1.0f, 1.0f);
      glUniform1f(locEmissive, 1.0f);
      glUniform1i(locUseTex, 1);
      glUniform2fv(locUVScale, 1, glm::value_ptr(bb.uvScale));
      glUniform2fv(locUVOffset, 1, glm::value_ptr(zeroOffset));

      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, GetTextureID(bb.sceneId, bb.size));
      glUniform1i(locTex, 0);

      quadMesh->Render();
    }
  }
}
