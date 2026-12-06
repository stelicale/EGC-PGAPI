#include "lab_m2/Cyberpunk7022/Utils.hpp"

#include <cmath>
#include <iostream>

#include "core/managers/resource_path.h"
#include "utils/text_utils.h"
#include "glm/gtc/constants.hpp"

using namespace std;

namespace m2
{
namespace Utils
{

void AppendGridIndices(std::vector<unsigned int> &indices, int rows, int cols, int stride)
{
    // Emit two triangles per quad cell across the parametric surface grid
    for (int i = 0; i < rows; ++i)
    {
        for (int j = 0; j < cols; ++j)
        {
            unsigned int row1 = static_cast<unsigned int>(i * stride);
            unsigned int row2 = static_cast<unsigned int>((i + 1) * stride);

            indices.push_back(row1 + j);
            indices.push_back(row2 + j);
            indices.push_back(row1 + j + 1);

            indices.push_back(row1 + j + 1);
            indices.push_back(row2 + j);
            indices.push_back(row2 + j + 1);
        }
    }
}

Mesh* CreateCircleMesh(const std::string &name, float radius, int segments)
{
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;
    // Allocate memory for vertices and indices
    vertices.reserve(segments + 2);
    indices.reserve(segments * 3);

    glm::vec3 norm(0.0f, 0.0f, 1.0f);
    // Center vertex (index 0)
    vertices.push_back(VertexFormat(glm::vec3(0.0f), glm::vec3(1.0f), norm, glm::vec2(0.5f)));

    // Perimeter vertices sampled uniformly around [0, 2*PI]
    for (int i = 0; i <= segments; ++i)
    {
        float theta = (static_cast<float>(i) / segments) * 2.0f * glm::pi<float>();
        float x = radius * cosf(theta);
        float y = radius * sinf(theta);
        vertices.push_back(VertexFormat(glm::vec3(x, y, 0.0f), glm::vec3(1.0f), norm, glm::vec2(0.5f)));
    }

    // Fan triangles connecting center (0) to consecutive perimeter points
    for (int i = 1; i <= segments; ++i)
    {
        indices.push_back(0);
        indices.push_back(static_cast<unsigned int>(i));
        indices.push_back(static_cast<unsigned int>(i + 1));
    }

    Mesh *mesh = new Mesh(name);
    mesh->InitFromData(vertices, indices);
    mesh->UseMaterials(false);
    return mesh;
}

Mesh* CreateRoundedRectMesh(const std::string &name,
                            float halfW, float halfH,
                            float cornerR, int cornerSteps,
                            bool rotateUV90CCW)
{
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;
    glm::vec3 frontNorm(0.0f, 0.0f, 1.0f);

    // Center vertex (index 0)
    vertices.push_back(VertexFormat(glm::vec3(0.0f), glm::vec3(1.0f), frontNorm, glm::vec2(0.5f, 0.5f)));

    // 4 corner arc centers in CCW order: Top-Right, Top-Left, Bottom-Left, Bottom-Right
    struct CornerDef { float cx, cy, startAngle; };
    CornerDef corners[4] = {
        {  halfW - cornerR,  halfH - cornerR, 0.0f },
        { -halfW + cornerR,  halfH - cornerR, glm::half_pi<float>() },
        { -halfW + cornerR, -halfH + cornerR, glm::pi<float>() },
        {  halfW - cornerR, -halfH + cornerR, 1.5f * glm::pi<float>() }
    };

    for (int c = 0; c < 4; ++c)
    {
        for (int s = 0; s <= cornerSteps; ++s)
        {
            float a = corners[c].startAngle + (static_cast<float>(s) / cornerSteps) * glm::half_pi<float>();
            float x = corners[c].cx + cornerR * cosf(a);
            float y = corners[c].cy + cornerR * sinf(a);

            // Normalized rect coordinates: nx in [0,1] (left->right), ny in [0,1] (bottom->top)
            float nx = (x / halfW) * 0.5f + 0.5f;
            float ny = (y / halfH) * 0.5f + 0.5f;

            // Map UVs either directly (horizontal source image) or rotated 90 deg CCW (portrait source)
            glm::vec2 uv = rotateUV90CCW ? glm::vec2(ny, nx) : glm::vec2(nx, 1.0f - ny);
            vertices.push_back(VertexFormat(glm::vec3(x, y, 0.0f), glm::vec3(1.0f), frontNorm, uv));
        }
    }

    int perimeterCount = static_cast<int>(vertices.size()) - 1;
    for (int i = 1; i <= perimeterCount; ++i)
    {
        int next = (i == perimeterCount) ? 1 : (i + 1);
        indices.push_back(0);
        indices.push_back(static_cast<unsigned int>(i));
        indices.push_back(static_cast<unsigned int>(next));
    }

    Mesh *mesh = new Mesh(name);
    mesh->InitFromData(vertices, indices);
    // Disable default material binding so Mesh::Render() does not overwrite GL_TEXTURE0 with white
    mesh->UseMaterials(false);
    return mesh;
}

// Tape/snake mesh
Mesh* CreateRibbon2DMesh(const std::string &name,
                         const std::vector<glm::vec2> &points,
                         float thickness,
                         bool closed)
{
    int n = static_cast<int>(points.size());
    float halfT = thickness * 0.5f;

    vector<VertexFormat> vertices;
    vector<unsigned int> indices;
    vertices.reserve((n + 1) * 2);
    indices.reserve(n * 6);

    glm::vec3 norm(0.0f, 0.0f, 1.0f);

    // Build shared left/right offset vertices at each sample point (zero miter gaps on curves)
    for (int i = 0; i < n; ++i)
    {
        glm::vec2 prev = points[(i == 0) ? (closed ? n - 1 : 0) : (i - 1)];
        glm::vec2 next = points[(i == n - 1) ? (closed ? 0 : n - 1) : (i + 1)];
        glm::vec2 tangent = next - prev;
        float len = glm::length(tangent);
        tangent = (len > 1e-5f) ? (tangent / len) : glm::vec2(1.0f, 0.0f);

        // Perpendicular normal in 2D XY plane
        glm::vec2 perp(-tangent.y, tangent.x);

        glm::vec2 pL = points[i] - perp * halfT;
        glm::vec2 pR = points[i] + perp * halfT;

        vertices.push_back(VertexFormat(glm::vec3(pL.x, pL.y, 0.0f), glm::vec3(1.0f), norm));
        vertices.push_back(VertexFormat(glm::vec3(pR.x, pR.y, 0.0f), glm::vec3(1.0f), norm));
    }

    int segCount = closed ? n : (n - 1);
    for (int i = 0; i < segCount; ++i)
    {
        int nextIdx = (i + 1) % n;
        unsigned int l0 = static_cast<unsigned int>(i * 2);
        unsigned int r0 = l0 + 1;
        unsigned int l1 = static_cast<unsigned int>(nextIdx * 2);
        unsigned int r1 = l1 + 1;

        indices.push_back(l0);
        indices.push_back(r0);
        indices.push_back(l1);

        indices.push_back(r0);
        indices.push_back(r1);
        indices.push_back(l1);
    }

    Mesh *mesh = new Mesh(name);
    mesh->InitFromData(vertices, indices);
    mesh->UseMaterials(false);
    return mesh;
}

// Border mesh for the 5 circles billboard
Mesh* CreateBorder2DMesh(const std::string &name,
                         float width, float height,
                         float inset, float thickness)
{
    vector<VertexFormat> vertices;
    vector<unsigned int> indices;
    glm::vec3 norm(0.0f, 0.0f, 1.0f);

    // Helper lambda appending one axis-aligned 2D rectangle (2 triangles)
    auto AddRect = [&](float x0, float y0, float x1, float y1) {
        unsigned int base = static_cast<unsigned int>(vertices.size());
        vertices.push_back(VertexFormat(glm::vec3(x0, y0, 0.0f), glm::vec3(1.0f), norm));
        vertices.push_back(VertexFormat(glm::vec3(x1, y0, 0.0f), glm::vec3(1.0f), norm));
        vertices.push_back(VertexFormat(glm::vec3(x1, y1, 0.0f), glm::vec3(1.0f), norm));
        vertices.push_back(VertexFormat(glm::vec3(x0, y1, 0.0f), glm::vec3(1.0f), norm));

        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 0);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
    };

    float halfT = thickness * 0.5f;
    // Top, Bottom, Left, and Right frame bars baked into one draw call
    AddRect(inset - halfT, inset - halfT, width - inset + halfT, inset + halfT);
    AddRect(inset - halfT, height - inset - halfT, width - inset + halfT, height - inset + halfT);
    AddRect(inset - halfT, inset - halfT, inset + halfT, height - inset + halfT);
    AddRect(width - inset - halfT, inset - halfT, width - inset + halfT, height - inset + halfT);

    Mesh *mesh = new Mesh(name);
    mesh->InitFromData(vertices, indices);
    mesh->UseMaterials(false);
    return mesh;
}

Mesh* LoadObjMesh(const std::string &name,
                  const std::string &dir,
                  const std::string &file)
{
    Mesh *mesh = new Mesh(name);
    mesh->LoadMesh(dir, file);
    mesh->UseMaterials(false);
    return mesh;
}

Texture2D* LoadTexture(const std::string &selfDir,
                       const std::string &filename,
                       GLenum wrapMode)
{
    Texture2D *tex = new Texture2D();
    string fullPath = PATH_JOIN(selfDir, RESOURCE_PATH::TEXTURES, filename);
    if (!tex->Load2D(fullPath.c_str(), wrapMode))
    {
        string fallback = PATH_JOIN("assets", "textures", filename);
        if (!tex->Load2D(fallback.c_str(), wrapMode))
        {
            delete tex;
            cout << "[WARNING] Utils::LoadTexture: Could not load " << filename << endl;
            return nullptr;
        }
    }
    return tex;
}

} // namespace Utils
} // namespace m2
