#pragma once

#include <vector>
#include <string>

#include "components/simple_scene.h"
#include "components/transform.h"
#include "core/gpu/frame_buffer.h"

#include "lab_m2/Cyberpunk7022/BillboardManager.hpp"
#include "lab_m2/Cyberpunk7022/BuildingManager.hpp"
#include "lab_m2/Cyberpunk7022/TrafficManager.hpp"
#include "lab_m2/Cyberpunk7022/CityEnvironment.hpp"

namespace m2
{
    // Cyberpunk7022: Coordinator Scene for Procedural Cyberpunk Metropolis
    // Orchestrates 3-pass Deferred Pipeline, modular subsystems, and inputs
    class Cyberpunk7022 : public gfxc::SimpleScene
    {
     public:
        Cyberpunk7022();
        ~Cyberpunk7022();

        void Init() override;

     private:
        void FrameStart() override;
        void Update(float deltaTimeSeconds) override;
        void FrameEnd() override;

        void OnInputUpdate(float deltaTime, int mods) override;
        void OnKeyPress(int key, int mods) override;
        void OnKeyRelease(int key, int mods) override;
        void OnMouseMove(int mouseX, int mouseY, int deltaX, int deltaY) override;
        void OnMouseBtnPress(int mouseX, int mouseY, int button, int mods) override;
        void OnMouseBtnRelease(int mouseX, int mouseY, int button, int mods) override;
        void OnMouseScroll(int mouseX, int mouseY, int offsetX, int offsetY) override;
        void OnWindowResize(int width, int height) override;

        // Initialization helpers
        void InitShaders();
        void InitMeshes();
        void InitSkybox();

        // Deferred rendering & spotlight shadow mapping passes
        void RenderBillboardScenes(float deltaTimeSeconds);
        void RenderShadowCasters(const glm::mat4 &lightView,
                                 const glm::mat4 &lightProj,
                                 const glm::vec3 *cullOrigin = nullptr,
                                 float cullRadius = 0.0f);
        void RenderGeometryPass();
        void RenderLightingPass();
        void RenderCompositionPass();

        unsigned int UploadCubeMapTexture(const std::string &pos_x, const std::string &pos_y, const std::string &pos_z,
                                          const std::string &neg_x, const std::string &neg_y, const std::string &neg_z);

     private:
        // Deferred rendering & headlight shadow mapping framebuffers
        FrameBuffer *frameBuffer;           // G-Buffer (positions, normals, colors + depth)
        FrameBuffer *lightBuffer;           // Accumulated lighting
        FrameBuffer *spotShadowBuffer;      // 512x512 reusable depth-only shadow map for car headlights

        // Modular Subsystem Managers
        TrafficManager *trafficManager;     // Routes, vehicle simulation & headlights
        BuildingManager *buildingManager;   // Procedural skyscraper geometry & instancing
        CityEnvironment *cityEnvironment;   // Island terrain, cliff walls & road geometry
        BillboardManager *billboardManager; // Mini-scenes, procedural meshes, text & ads

        // Skybox texture ID
        unsigned int skyboxTextureID;
    };
}   // namespace m2
