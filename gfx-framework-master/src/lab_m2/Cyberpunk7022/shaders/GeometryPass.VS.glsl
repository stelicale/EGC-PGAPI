#version 330

// Deferred Shading: Geometry Pass Vertex Shader (Pass 1)

layout(location = 0) in vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_texture_coord;

uniform mat4 Model;
uniform mat4 View;
uniform mat4 Projection;

out vec2 frag_uv;
out vec3 frag_world_pos;
out vec3 frag_world_norm;

void main()
{
    // Transform vertex to 3D World space
    vec4 wpos = Model * vec4(v_position, 1.0);
    frag_world_pos = wpos.xyz;

    // Transform normal vector to World space
    frag_world_norm = normalize(mat3(Model) * v_normal);

    // Forward UV texture coordinates to the fragment shader
    frag_uv = v_texture_coord;

    // Transform to Clip coordinates
    gl_Position = Projection * View * wpos;
}
