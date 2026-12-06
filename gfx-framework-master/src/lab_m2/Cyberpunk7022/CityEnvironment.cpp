#include "lab_m2/Cyberpunk7022/CityEnvironment.hpp"

#include "glm/gtc/type_ptr.hpp"
#include "glm/gtc/matrix_transform.hpp"

using namespace std;
using namespace m2;

CityEnvironment::CityEnvironment()
    : curvedRoadMesh(nullptr)
{
}

CityEnvironment::~CityEnvironment()
{
    delete curvedRoadMesh;
}

// Builds a single continuous quad-strip ribbon mesh along the curved road.
// Sharing edge vertices between consecutive segments eliminates
// all triangular wedge gaps that occur when placing separate rotated boxes.
void CityEnvironment::BuildCurvedRoadMesh(const Route &curvedRoute)
{
    const int numSamples = 180;
    const float halfWidth = 2.8f;
    const float roadY = 0.018f;   // Strictly above straight roads (max 0.015f) to avoid Z-fighting

    std::vector<VertexFormat> vertices;
    std::vector<unsigned int> indices;
    vertices.reserve((numSamples + 1) * 2);
    indices.reserve(numSamples * 6);

    glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 asphaltColor(0.015f, 0.015f, 0.02f);

    for (int i = 0; i <= numSamples; ++i)
    {
        float u = static_cast<float>(i) / static_cast<float>(numSamples);
        glm::vec3 tan;
        glm::vec3 center = curvedRoute.Sample(u, tan);
        glm::vec3 right = glm::normalize(glm::cross(tan, up));

        glm::vec3 leftPos = glm::vec3(center.x, roadY, center.z) - right * halfWidth;
        glm::vec3 rightPos = glm::vec3(center.x, roadY, center.z) + right * halfWidth;

        // VertexFormat(position, color, normal): normal must be straight up (0, 1, 0)
        vertices.push_back(VertexFormat(leftPos, asphaltColor, up));
        vertices.push_back(VertexFormat(rightPos, asphaltColor, up));
    }

    for (int i = 0; i < numSamples; ++i)
    {
        unsigned int l0 = static_cast<unsigned int>(i * 2);
        unsigned int r0 = l0 + 1;
        unsigned int l1 = l0 + 2;
        unsigned int r1 = l0 + 3;

        // Two counter-clockwise triangles forming a seamless road quad
        indices.push_back(l0);
        indices.push_back(r0);
        indices.push_back(l1);

        indices.push_back(r0);
        indices.push_back(r1);
        indices.push_back(l1);
    }

    curvedRoadMesh = new Mesh("curved_ring_road");
    curvedRoadMesh->InitFromData(vertices, indices);
    curvedRoadMesh->UseMaterials(false);
}

void CityEnvironment::DrawMesh(Mesh *mesh,
                              int locModel, int locColor, int locEmissive,
                              const glm::mat4 &modelMatrix,
                              const glm::vec3 &color,
                              float emissive)
{
    glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(modelMatrix));
    glUniform3fv(locColor, 1, glm::value_ptr(color));
    glUniform1f(locEmissive, emissive);
    mesh->Render();
}

void CityEnvironment::RenderRoadsAndGround(Shader *shader,
                                          const std::unordered_map<std::string, Mesh*> &meshes,
                                          const glm::mat4 &viewMatrix,
                                          const glm::mat4 &projMatrix,
                                          const Route &curvedRoute)
{
    glUseProgram(shader->program);

    glUniformMatrix4fv(shader->loc_view_matrix, 1, GL_FALSE, glm::value_ptr(viewMatrix));
    glUniformMatrix4fv(shader->loc_projection_matrix, 1, GL_FALSE, glm::value_ptr(projMatrix));

    // Cache uniform locations once per frame rather than querying on every draw call
    int locModel = shader->loc_model_matrix;
    int locColor = shader->GetUniformLocation("object_color");
    int locEmissive = shader->GetUniformLocation("emissive_factor");
    int locUseTex = shader->GetUniformLocation("use_texture");

    glUniform1i(locUseTex, 0);

    Mesh *planeMesh = meshes.at("plane");
    Mesh *boxMesh = meshes.at("box");

    // Floating Island Green Ground Platform (140 x 140 meters at y = -0.02f)
    {
        glm::mat4 model = glm::translate(glm::mat4(1), glm::vec3(0, -0.02f, 0));
        model = glm::scale(model, glm::vec3(2.8f, 1.0f, 2.8f)); // plane50 (50x50) * 2.8 = 140 x 140 m
        glm::vec3 darkGreenGround(0.06f, 0.16f, 0.08f);
        DrawMesh(planeMesh, locModel, locColor, locEmissive, model, darkGreenGround, 0.0f);
    }

    // Black Asphalt Roads
    glm::vec3 blackRoadColor(0.015f, 0.015f, 0.02f);

    // Main North-South Avenue (width 9.6m: 4 distinct traffic lanes across island)
    {
        glm::mat4 model = glm::translate(glm::mat4(1), glm::vec3(0.0f, 0.002f, 0.0f));
        model = glm::scale(model, glm::vec3(9.6f, 0.02f, 140.0f));
        DrawMesh(boxMesh, locModel, locColor, locEmissive, model, blackRoadColor, 0.0f);
    }

    // Main East-West Avenue (width 9.6m: 4 distinct traffic lanes across island)
    {
        glm::mat4 model = glm::translate(glm::mat4(1), glm::vec3(0.0f, 0.005f, 0.0f));
        model = glm::scale(model, glm::vec3(140.0f, 0.02f, 9.6f));
        DrawMesh(boxMesh, locModel, locColor, locEmissive, model, blackRoadColor, 0.0f);
    }

    // Secondary Streets, reaching the green platform edges
    for (float xOff : { -26.0f, 26.0f })
    {
        glm::mat4 model = glm::translate(glm::mat4(1), glm::vec3(xOff, 0.003f, 0.0f));
        model = glm::scale(model, glm::vec3(5.0f, 0.015f, 140.0f));
        DrawMesh(boxMesh, locModel, locColor, locEmissive, model, blackRoadColor, 0.0f);
    }
    for (float zOff : { -26.0f, 26.0f })
    {
        glm::mat4 model = glm::translate(glm::mat4(1), glm::vec3(0.0f, 0.004f, zOff));
        model = glm::scale(model, glm::vec3(140.0f, 0.015f, 5.0f));
        DrawMesh(boxMesh, locModel, locColor, locEmissive, model, blackRoadColor, 0.0f);
    }

    //  Smooth Curved Ring Boulevard (single continuous quad-strip mesh -> zero gaps!)
    if (!curvedRoadMesh)
    {
        BuildCurvedRoadMesh(curvedRoute);
    }
    DrawMesh(curvedRoadMesh, locModel, locColor, locEmissive, glm::mat4(1.0f), blackRoadColor, 0.0f);
}
