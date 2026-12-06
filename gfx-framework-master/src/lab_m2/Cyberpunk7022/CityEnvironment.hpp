#pragma once

#include <vector>
#include <string>
#include <unordered_map>

#include "glm/glm.hpp"
#include "core/gpu/mesh.h"
#include "core/gpu/shader.h"
#include "lab_m2/Cyberpunk7022/TrafficManager.hpp"

namespace m2
{
    // CityEnvironment: Manages floating island terrain, cliff walls, and roads
    class CityEnvironment
    {
     public:
        CityEnvironment();
        ~CityEnvironment();

        void RenderRoadsAndGround(Shader *shader,
                                  const std::unordered_map<std::string, Mesh*> &meshes,
                                  const glm::mat4 &viewMatrix,
                                  const glm::mat4 &projMatrix,
                                  const Route &curvedRoute);

     private:
        void BuildCurvedRoadMesh(const Route &curvedRoute);
        void DrawMesh(Mesh *mesh,
                      int locModel, int locColor, int locEmissive,
                      const glm::mat4 &modelMatrix,
                      const glm::vec3 &color,
                      float emissive = 0.0f);

     private:
        Mesh *curvedRoadMesh; // Continuous gap-free procedural ribbon mesh for the curved ring boulevard
    };
}   // namespace m2
