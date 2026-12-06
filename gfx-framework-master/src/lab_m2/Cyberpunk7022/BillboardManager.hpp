#pragma once

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/gpu/frame_buffer.h"
#include "core/gpu/mesh.h"
#include "core/gpu/shader.h"
#include "core/gpu/texture2D.h"
#include "glm/glm.hpp"

namespace m2 {
// Spatial and visual properties of one in-world billboard instance
struct BillboardInfo {
  glm::vec3 position;
  float poleHeight;
  float rotationY;
  glm::vec2 size;
  int sceneId; // 1: Car 3D, 2: Procedural 3D, 3: 2D Bezier Ad
  glm::vec2
      uvScale; // factor to fit the FBO texture without aspect-ratio stretching
};

// Cubic Bezier curve segment defined by 4 control points in 2D
struct BezierSegment2D {
  glm::vec2 p0, p1, p2, p3;
};

// Closed composite loop formed by multiple cubic Bezier segments
struct BezierLoop2D {
  std::vector<BezierSegment2D> segments;
  glm::vec2 Evaluate(float s) const;
};

// 2D render target + pre-built static meshes (border & 5 tracks) for one Scene 3 billboard shape
struct Canvas2D {
  FrameBuffer *fbo = nullptr;
  int width = 0;
  int height = 0;
  Mesh *borderMesh = nullptr;
  std::vector<Mesh *> trackMeshes;
};

// Handles offscreen billboard mini-scenes and in-world screen/frame rendering
class BillboardManager {
public:
  BillboardManager();
  ~BillboardManager();

  void Init(const std::string &selfDir,
            std::unordered_map<std::string, Shader *> &shaders,
            std::unordered_map<std::string, Mesh *> &meshes);

  void InitBillboards();

  void RenderScenes(float deltaTimeSeconds,
                    std::unordered_map<std::string, Shader *> &shaders,
                    std::unordered_map<std::string, Mesh *> &meshes);

  void RenderBillboards(Shader *shader,
                        const std::unordered_map<std::string, Mesh *> &meshes,
                        const glm::mat4 &viewMatrix,
                        const glm::mat4 &projMatrix,
                        const glm::vec3 *cullOrigin = nullptr,
                        float cullRadius = 0.0f);

  unsigned int GetTextureID(int sceneId, const glm::vec2 &size) const;
  const std::vector<BillboardInfo> &GetBillboards() const { return billboards; }

private:
  void InitProceduralMeshes();
  void InitLicensePlate(const std::string &selfDir);
  void InitScene2D();

  void RenderSceneCar(float deltaTimeSeconds, Shader *colorShader,
                      Mesh *carMesh, Mesh *boxMesh);
  void RenderSceneProcedural(Shader *shadowDepthPassShader,
                             Shader *shadowReceiverPassShader, Mesh *boxMesh);
  void RenderScene2D(Shader *colorShader);

private:
  // Offscreen framebuffers for Scene 1 (Car) and Scene 2 (Procedural + Shadow
  // Map)
  FrameBuffer *fboCar;
  FrameBuffer *fboProc;
  FrameBuffer *fboProcShadow;
  bool sceneProcRendered; // Scene 2 is 100% static -> render once instead of
                          // every frame

  // Pre-baked 2K aspect canvases for Scene 3: Wide (2:1), Square (1:1), Tall (1:2)
  std::array<Canvas2D, 3> canvases2D;
  std::vector<BezierLoop2D> bezierTracks;
  std::array<glm::vec3, 5> trackColors;

  // Procedural 3D meshes for Scene 2
  Mesh *meshRevolution;
  Mesh *meshTranslation;
  Mesh *meshRing;

  // Procedural 2D circle disk for Scene 3
  Mesh *meshCircle2D;

  // Rounded-corner license plate for Scene 1 showcase car
  Mesh *meshPlate;
  Texture2D *plateTexture;

  // All 24 in-world billboard instances
  std::vector<BillboardInfo> billboards;
};
} // namespace m2
