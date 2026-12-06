#version 330

// Render the objects in the billboard scene from the LIGHT's perspective:
// - The camera is temporarily replaced by the directional light source.
// - We transform every vertex into the light's clip space.
// - OpenGL's depth buffer automatically records how far each surface is from the light.

layout(location = 0) in vec3 v_position;

uniform mat4 Model;
uniform mat4 LightSpaceMatrix; // Combined projection and view matrix from the light's POV

void main()
{
    // Project vertex into light space
    gl_Position = LightSpaceMatrix * Model * vec4(v_position, 1.0);
}
