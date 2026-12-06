#version 330

// Deferred Shading: Geometry Pass Fragment Shader (Pass 1 - G-Buffer Output)
//
// Supports both solid colors (e.g. roads, walls) and dynamic textures (e.g. billboard screens
// receiving the FBO render targets from the 3 mini-scenes).

in vec2 frag_uv;
in vec3 frag_world_pos;
in vec3 frag_world_norm;

uniform sampler2D u_texture;      // Bound texture (e.g. billboard screen FBO texture)
uniform int use_texture;          // 1 if object uses texture, 0 if using flat object_color
uniform vec3 object_color;        // Solid RGB base color
uniform float emissive_factor;    // Emissive factor (1.0 for billboard screens so they glow in the dark)
uniform vec2 uv_scale;            // Scaling factor for UV texture mapping
uniform vec2 uv_offset;           // Offset factor for UV texture mapping

layout(location = 0) out vec4 out_world_position; // World Position (XYZ) + 1.0 in W
layout(location = 1) out vec4 out_world_normal;   // World Normal (XYZ)
layout(location = 2) out vec4 out_color;          // Base Albedo (RGB) + Emissive (A)

void main()
{
    vec3 col = object_color;

    // If texturing is enabled (e.g. for billboard display faces)
    if (use_texture == 1)
    {
        // Adjust UV coordinates with scale and offset (center: 0.5)
        vec2 uv = (frag_uv - 0.5) * uv_scale + 0.5 + uv_offset;
        col *= texture(u_texture, uv).rgb;
    }

    // Output 3D position in world space. W = 1.0 identifies this as foreground geometry
    out_world_position = vec4(frag_world_pos, 1.0);

    // Output unit normal vector pointing perpendicular outward from the surface
    out_world_normal = vec4(normalize(frag_world_norm), 0.0);

    // Output surface color (RGB) and whether it self-illuminates (Alpha = emissive_factor)
    out_color = vec4(col, emissive_factor);
}
