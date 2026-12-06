#version 330

// BillboardContent Vertex Shader (Direct 3D & 2D Sub-scene Rendering)

layout(location = 0) in vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_texture_coord;

uniform mat4 Model;
uniform mat4 View;
uniform mat4 Projection;

out vec3 frag_pos;
out vec3 frag_normal;
out vec2 frag_uv;

void main()
{
    // Calculate world position of the vertex
    vec4 wpos = Model * vec4(v_position, 1.0);
    frag_pos = wpos.xyz;

    // Calculate normal vector in world coordinates
    frag_normal = normalize(mat3(Model) * v_normal);

    // Pass UV coordinates
    frag_uv = v_texture_coord;

    // Transform to clip space (works for both Orthographic 2D and Perspective 3D)
    gl_Position = Projection * View * wpos;
}
