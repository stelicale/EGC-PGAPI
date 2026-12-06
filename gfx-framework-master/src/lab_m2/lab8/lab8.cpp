#include "lab_m2/lab8/lab8.h"

#include <vector>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "pfd/portable-file-dialogs.h"

using namespace std;
using namespace m2;


/*
 *  To find out more about `FrameStart`, `Update`, `FrameEnd`
 *  and the order in which they are called, see `world.cpp`.
 */


Lab8::Lab8()
{
    outputMode = 0;
    gpuProcessing = false;
    saveScreenToImage = false;
    window->SetSize(600, 600);
}


Lab8::~Lab8()
{
}


void Lab8::Init()
{
    // Load default texture fore imagine processing
    originalImage = TextureManager::LoadTexture(PATH_JOIN(window->props.selfDir, RESOURCE_PATH::TEXTURES, "cube", "pos_x.png"), nullptr, "image", true, true);
    processedImage = TextureManager::LoadTexture(PATH_JOIN(window->props.selfDir, RESOURCE_PATH::TEXTURES, "cube", "pos_x.png"), nullptr, "newImage", true, true);

    {
        Mesh* mesh = new Mesh("quad");
        mesh->LoadMesh(PATH_JOIN(window->props.selfDir, RESOURCE_PATH::MODELS, "primitives"), "quad.obj");
        mesh->UseMaterials(false);
        meshes[mesh->GetMeshID()] = mesh;
    }

    std::string shaderPath = PATH_JOIN(window->props.selfDir, SOURCE_PATH::M2, "Lab8", "shaders");

    // Create a shader program for particle system
    {
        Shader *shader = new Shader("ImageProcessing");
        shader->AddShader(PATH_JOIN(shaderPath, "VertexShader.glsl"), GL_VERTEX_SHADER);
        shader->AddShader(PATH_JOIN(shaderPath, "FragmentShader.glsl"), GL_FRAGMENT_SHADER);

        shader->CreateAndLink();
        shaders[shader->GetName()] = shader;
    }
}


void Lab8::FrameStart()
{
}


void Lab8::Update(float deltaTimeSeconds)
{
    ClearScreen();

    auto shader = shaders["ImageProcessing"];
    shader->Use();

    if (saveScreenToImage)
    {
        window->SetSize(originalImage->GetWidth(), originalImage->GetHeight());
    }

    int flip_loc = shader->GetUniformLocation("flipVertical");
    glUniform1i(flip_loc, saveScreenToImage ? 0 : 1);

    int screenSize_loc = shader->GetUniformLocation("screenSize");
    glm::ivec2 resolution = window->GetResolution();
    glUniform2i(screenSize_loc, resolution.x, resolution.y);

    int outputMode_loc = shader->GetUniformLocation("outputMode");
    glUniform1i(outputMode_loc, gpuProcessing ? outputMode : 0);

    int locTexture = shader->GetUniformLocation("textureImage");
    glUniform1i(locTexture, 0);

    auto textureImage = (gpuProcessing == true) ? originalImage : processedImage;
    textureImage->BindToTextureUnit(GL_TEXTURE0);

    RenderMesh(meshes["quad"], shader, glm::mat4(1));

    if (saveScreenToImage)
    {
        saveScreenToImage = false;

        GLenum format = GL_RGB;
        if (originalImage->GetNrChannels() == 4)
        {
            format = GL_RGBA;
        }

        glReadPixels(0, 0, originalImage->GetWidth(), originalImage->GetHeight(), format, GL_UNSIGNED_BYTE, processedImage->GetImageData());
        processedImage->UploadNewData(processedImage->GetImageData());
        SaveImage("shader_processing_" + std::to_string(outputMode));

        float aspectRatio = static_cast<float>(originalImage->GetWidth()) / originalImage->GetHeight();
        window->SetSize(static_cast<int>(600 * aspectRatio), 600);
    }
}


void Lab8::FrameEnd()
{
    DrawCoordinateSystem();
}


void Lab8::OnFileSelected(const std::string &fileName)
{
    if (fileName.size())
    {
        std::cout << fileName << endl;
        originalImage = TextureManager::LoadTexture(fileName, nullptr, "image", true, true);
        processedImage = TextureManager::LoadTexture(fileName, nullptr, "newImage", true, true);

        float aspectRatio = static_cast<float>(originalImage->GetWidth()) / originalImage->GetHeight();
        window->SetSize(static_cast<int>(600 * aspectRatio), 600);

        if (!gpuProcessing)
        {
            ApplyFilterCPU();
        }
    }
}


void Lab8::Original()
{
    unsigned int channels = originalImage->GetNrChannels();
    unsigned char* data = originalImage->GetImageData();
    unsigned char* newData = processedImage->GetImageData();

    glm::ivec2 imageSize = glm::ivec2(originalImage->GetWidth(), originalImage->GetHeight());
    size_t totalBytes = static_cast<size_t>(imageSize.x) * imageSize.y * channels;
    memcpy(newData, data, totalBytes);

    processedImage->UploadNewData(newData);
}


void Lab8::GrayScale()
{
    unsigned int channels = originalImage->GetNrChannels();
    unsigned char* data = originalImage->GetImageData();
    unsigned char* newData = processedImage->GetImageData();

    if (channels < 3)
        return;

    glm::ivec2 imageSize = glm::ivec2(originalImage->GetWidth(), originalImage->GetHeight());

    for (int i = 0; i < imageSize.y; i++)
    {
        for (int j = 0; j < imageSize.x; j++)
        {
            int offset = channels * (i * imageSize.x + j);

            // Reset save image data
            char value = static_cast<char>(data[offset + 0] * 0.2f + data[offset + 1] * 0.71f + data[offset + 2] * 0.07);
            memset(&newData[offset], value, 3);
        }
    }

    processedImage->UploadNewData(newData);
}


void Lab8::Blur(int blurRadius)
{
    unsigned int channels = originalImage->GetNrChannels();
    unsigned char* data = originalImage->GetImageData();
    unsigned char* newData = processedImage->GetImageData();

    if (channels < 3)
        return;

    glm::ivec2 imageSize = glm::ivec2(originalImage->GetWidth(), originalImage->GetHeight());
    float samples = static_cast<float>((2 * blurRadius + 1) * (2 * blurRadius + 1));

    for (int i = 0; i < imageSize.y; i++)
    {
        for (int j = 0; j < imageSize.x; j++)
        {
            int offset = channels * (i * imageSize.x + j);
            float sum[3] = { 0.0f, 0.0f, 0.0f };

            for (int di = -blurRadius; di <= blurRadius; di++)
            {
                for (int dj = -blurRadius; dj <= blurRadius; dj++)
                {
                    int ni = glm::clamp(i + di, 0, imageSize.y - 1);
                    int nj = glm::clamp(j + dj, 0, imageSize.x - 1);
                    int neighborOffset = channels * (ni * imageSize.x + nj);

                    sum[0] += data[neighborOffset + 0];
                    sum[1] += data[neighborOffset + 1];
                    sum[2] += data[neighborOffset + 2];
                }
            }

            newData[offset + 0] = static_cast<unsigned char>(sum[0] / samples);
            newData[offset + 1] = static_cast<unsigned char>(sum[1] / samples);
            newData[offset + 2] = static_cast<unsigned char>(sum[2] / samples);
            if (channels == 4)
            {
                newData[offset + 3] = data[offset + 3];
            }
        }
    }

    processedImage->UploadNewData(newData);
}


void Lab8::Median(int radius)
{
    unsigned int channels = originalImage->GetNrChannels();
    unsigned char* data = originalImage->GetImageData();
    unsigned char* newData = processedImage->GetImageData();

    if (channels < 3)
        return;

    glm::ivec2 imageSize = glm::ivec2(originalImage->GetWidth(), originalImage->GetHeight());
    int windowSamples = (2 * radius + 1) * (2 * radius + 1);

    std::vector<std::pair<float, int>> intensityAndOffset(windowSamples);

    for (int i = 0; i < imageSize.y; i++)
    {
        for (int j = 0; j < imageSize.x; j++)
        {
            int offset = channels * (i * imageSize.x + j);
            int count = 0;

            for (int di = -radius; di <= radius; di++)
            {
                for (int dj = -radius; dj <= radius; dj++)
                {
                    int ni = glm::clamp(i + di, 0, imageSize.y - 1);
                    int nj = glm::clamp(j + dj, 0, imageSize.x - 1);
                    int neighborOffset = channels * (ni * imageSize.x + nj);

                    float intensity = 0.21f * data[neighborOffset + 0] +
                                      0.71f * data[neighborOffset + 1] +
                                      0.07f * data[neighborOffset + 2];

                    intensityAndOffset[count++] = { intensity, neighborOffset };
                }
            }

            // Sort vector of intensities
            std::sort(intensityAndOffset.begin(), intensityAndOffset.end(),
                      [](const std::pair<float, int>& a, const std::pair<float, int>& b) {
                          return a.first < b.first;
                      });

            // Select median value
            int medianNeighborOffset = intensityAndOffset[count / 2].second;
            newData[offset + 0] = data[medianNeighborOffset + 0];
            newData[offset + 1] = data[medianNeighborOffset + 1];
            newData[offset + 2] = data[medianNeighborOffset + 2];
            if (channels == 4)
            {
                newData[offset + 3] = data[offset + 3];
            }
        }
    }

    processedImage->UploadNewData(newData);
}


void Lab8::ApplyFilterCPU()
{
    switch (outputMode)
    {
        case 1:
            GrayScale();
            break;
        case 2:
            Blur(3);
            break;
        case 3:
            Median(2);
            break;
            break;
        default:
            Original();
            break;
    }
}


void Lab8::SaveImage(const std::string &fileName)
{
    cout << "Saving image! ";
    processedImage->SaveToFile((fileName + ".png").c_str());
    cout << "[Done]" << endl;
}


void Lab8::OpenDialog()
{
    std::vector<std::string> filters =
    {
        "Image Files", "*.png *.jpg *.jpeg *.bmp *.tga *.gif",
        "All Files", "*"
    };

    auto selection = pfd::open_file("Select a file", ".", filters).result();
    if (!selection.empty())
    {
        std::cout << "User selected file " << selection[0] << "\n";
        OnFileSelected(selection[0]);
    }
}


/*
 *  These are callback functions. To find more about callbacks and
 *  how they behave, see `input_controller.h`.
 */


void Lab8::OnInputUpdate(float deltaTime, int mods)
{
    // Treat continuous update based on input
}


void Lab8::OnKeyPress(int key, int mods)
{
    // Add key press event
    if (key == GLFW_KEY_F || key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE)
    {
        OpenDialog();
    }

    if (key == GLFW_KEY_E)
    {
        gpuProcessing = !gpuProcessing;
        if (gpuProcessing == false)
        {
            ApplyFilterCPU();
        }
        cout << "Processing on GPU: " << (gpuProcessing ? "true" : "false") << endl;
    }

    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_4)
    {
        outputMode = key - GLFW_KEY_0;

        if (gpuProcessing == false)
        {
            ApplyFilterCPU();
        }
    }

    if (key == GLFW_KEY_S)
    {
        if (!gpuProcessing)
        {
            SaveImage("processCPU_" + std::to_string(outputMode));
        } else {
            saveScreenToImage = true;
        }
    }
}


void Lab8::OnKeyRelease(int key, int mods)
{
    // Add key release event
}


void Lab8::OnMouseMove(int mouseX, int mouseY, int deltaX, int deltaY)
{
    // Add mouse move event
}


void Lab8::OnMouseBtnPress(int mouseX, int mouseY, int button, int mods)
{
    // Add mouse button press event
}


void Lab8::OnMouseBtnRelease(int mouseX, int mouseY, int button, int mods)
{
    // Add mouse button release event
}


void Lab8::OnMouseScroll(int mouseX, int mouseY, int offsetX, int offsetY)
{
    // Treat mouse scroll event
}


void Lab8::OnWindowResize(int width, int height)
{
    // Treat window resize event
}
