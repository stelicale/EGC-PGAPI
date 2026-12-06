#pragma once

#include <string>
#include <vector>

#include "core/gpu/mesh.h"
#include "core/gpu/texture2D.h"
#include "glm/glm.hpp"

namespace m2 {
// Shared math, procedural geometry builders, and resource loaders
namespace Utils {
// Evaluates a cubic Bezier curve B(t) for any scalar or vector type T (float,
// vec2, vec3)
template <typename T>
inline T EvalCubicBezier(const T &p0, const T &p1, const T &p2, const T &p3,
                         float t) {
  float u = 1.0f - t;
  return (u * u * u) * p0 + (3.0f * u * u * t) * p1 + (3.0f * u * t * t) * p2 +
         (t * t * t) * p3;
}

// The derivative of the cubic Bezier curve is the tangent of the curve
template <typename T>
inline T EvalCubicBezierDeriv(const T &p0, const T &p1, const T &p2,
                              const T &p3, float t) {
  float u = 1.0f - t;
  return (3.0f * u * u) * (p1 - p0) + (6.0f * u * t) * (p2 - p1) +
         (3.0f * t * t) * (p3 - p2);
}

// Turn a regular 2D grid of vertices into a solid triangle mesh
// (splits each of the rows x cols quad cells into 2 triangles; stride = vertices per row)
void AppendGridIndices(std::vector<unsigned int> &indices, int rows, int cols,
                       int stride);

// Builds a flat 2D disk mesh centered at the origin with the given radius and
// segment count
Mesh *CreateCircleMesh(const std::string &name, float radius, int segments);

// Builds a rounded-corner textured rectangle mesh (used for car license plates)
// rotateUV90CCW: true maps a vertical portrait texture 90 deg counter-clockwise
// onto the horizontal rect
Mesh *CreateRoundedRectMesh(const std::string &name, float halfW, float halfH,
                            float cornerR, int cornerSteps, bool rotateUV90CCW);

// Builds a continuous, gap-free 2D ribbon mesh along a polyline (used for
// static Bezier tracks)
Mesh *CreateRibbon2DMesh(const std::string &name,
                         const std::vector<glm::vec2> &points, float thickness,
                         bool closed);

// Builds a 4-sided 2D rectangular border frame into a single static mesh
Mesh *CreateBorder2DMesh(const std::string &name, float width, float height,
                         float inset, float thickness);

// Loads an .obj mesh with built-in materials disabled so shaders control
// surface colors cleanly
Mesh *LoadObjMesh(const std::string &name, const std::string &dir,
                  const std::string &file);

// Loads a 2D texture from RESOURCE_PATH::TEXTURES with fallback to relative
// assets/textures path
Texture2D *LoadTexture(const std::string &selfDir, const std::string &filename,
                       GLenum wrapMode = GL_CLAMP_TO_EDGE);
} // namespace Utils
} // namespace m2
