#version 330

// Deferred Shading: Composition Pass Vertex Shader

layout(location = 0) in vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_texture_coord;

out vec2 texture_coord; // UV texture coordinates
out vec2 v_ndc; // Normalized Device Coordinates

void main()
{
    texture_coord = v_texture_coord;
    v_ndc = v_position.xy;
    gl_Position = vec4(v_position, 1.0);
}
