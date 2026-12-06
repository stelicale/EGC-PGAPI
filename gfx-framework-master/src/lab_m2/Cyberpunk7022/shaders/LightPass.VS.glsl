#version 330

// In Deferred Shading:
//
// For each light (e.g. car spotlight), we render a 3D bounding geometry (a sphere
// scaled by the light's radius). The rasterizer then ONLY executes the fragment
// shader for the pixels covered by this sphere on screen
//
// Pixels outside the sphere are skipped automatically

layout(location = 0) in vec3 v_position;

uniform mat4 Model;      // Position and radius scaling of the light's bounding sphere
uniform mat4 View;       // Camera view matrix
uniform mat4 Projection; // Camera perspective projection matrix

void main()
{
    // Transform light volume sphere vertices into clip coordinates
    gl_Position = Projection * View * Model * vec4(v_position, 1.0);
}
