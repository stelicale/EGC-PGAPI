#version 330

layout(location = 0) in vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_texture_coord;

uniform mat4 Model;
uniform mat4 View;
uniform mat4 Projection;
uniform mat4 LightSpaceMatrix; // Light's Projection * View matrix

out vec3 frag_pos;
out vec3 frag_normal;
out vec4 frag_pos_light_space;

void main()
{
    // Transform vertex to world space
    vec4 world_pos = Model * vec4(v_position, 1.0);
    frag_pos = world_pos.xyz;

    // Transform normal to world space
    frag_normal = normalize(mat3(Model) * v_normal);

    // Project vertex into light space for shadow mapping comparison
    frag_pos_light_space = LightSpaceMatrix * world_pos;

    // Project vertex to camera clip space for on-screen display
    gl_Position = Projection * View * world_pos;
}
