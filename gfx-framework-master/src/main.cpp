#include <ctime>
#include <iostream>

#include "core/engine.h"
#include "components/simple_scene.h"

#include <GLFW/glfw3.h>

#if defined(WITH_LAB_M1)
#include "lab_m1/lab_list.h"
#endif

#if defined(WITH_LAB_M2)
#include "lab_m2/lab_list.h"
#endif

#if defined(WITH_LAB_EXTRA)
#include "lab_extra/lab_list.h"
#endif

#ifdef _WIN32
PREFER_DISCRETE_GPU_NVIDIA;
PREFER_DISCRETE_GPU_AMD;
#endif

std::string GetParentDir(const std::string &filePath)
{
    size_t pos = filePath.find_last_of("\\/");
    return (std::string::npos == pos) ? "." : filePath.substr(0, pos);
}

int main(int argc, char **argv)
{
    srand((unsigned int)time(NULL));

    // Initialize GLFW to query primary monitor resolution so render starts at maximum size
    glfwInit();
    GLFWmonitor *primaryMonitor = glfwGetPrimaryMonitor();
    glm::ivec2 maxResolution(1920, 1080);
    if (primaryMonitor)
    {
        const GLFWvidmode *mode = glfwGetVideoMode(primaryMonitor);
        if (mode)
        {
            maxResolution = glm::ivec2(mode->width, mode->height);
        }
    }

    // Start with maximized window hint
    glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

    // Create a window property structure
    WindowProperties wp;
    wp.resolution = maxResolution;
    wp.resizable = true;
    wp.vSync = true;
    wp.selfDir = GetParentDir(std::string(argv[0]));
    wp.name = "N-are conversatie furnica cu bocancul";

    // Init the Engine and create a new window with the defined properties
    (void)Engine::Init(wp);

    // Ensure the window is maximized from start
    GLFWwindow *currentWindow = glfwGetCurrentContext();
    if (currentWindow)
    {
        glfwMaximizeWindow(currentWindow);
    }

    // Create a new 3D world and start running it
    World *world = new m2::Cyberpunk7022();

    world->Init();
    world->Run();

    // Signals to the Engine to release the OpenGL context
    Engine::Exit();

    return 0;
}
