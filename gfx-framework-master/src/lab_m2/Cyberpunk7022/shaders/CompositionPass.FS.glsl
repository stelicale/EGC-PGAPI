#version 330

// Deferred Shading: Composition Pass Fragment Shader
//
// Combines G-Buffer attributes (albedo, emissive, positions, normals, accumulated lighting).
// Samples skybox cubemap for background pixels.
// Final result of the entire deferred shading process, ready to be displayed on screen.

in vec2 texture_coord;
in vec2 v_ndc;

uniform sampler2D texture_position;     // World-space position (XYZ) and foreground flag (W = 1.0 geometry, 0.0 sky)
uniform sampler2D texture_color;        // Base albedo (RGB) and emissive factor (A)
uniform sampler2D texture_depth;        // Depth buffer used to identify background/sky pixels
uniform sampler2D texture_light;        // Accumulated lighting from Pass 2 (ambient night + car spotlights)
uniform samplerCube texture_cubemap;    // 6-face skybox cubemap texture sampled for background pixels

uniform mat4 inv_view_matrix;           // Inverse camera view matrix to convert view-space rays to world space
uniform mat4 inv_projection_matrix;     // Inverse camera projection matrix to unproject NDC coordinates to view space

layout(location = 0) out vec4 out_color;

void main()
{
    // texture_depth contain a single value, in variable 'x' in range [0, 1]
    float depth = texture(texture_depth, texture_coord).x;
    vec4 world_pos_data = texture(texture_position, texture_coord);

    // Skybox sample for background pixels
    // Identified by depth >= 0.999f or clear position tag (w == 0.0)
    if (depth >= 0.999f || world_pos_data.w == 0.0)
    {
        // Unproject NDC coordinate at the far plane (z = 1.0 in NDC)
        vec4 ndc = vec4(v_ndc, 1.0, 1.0);
        vec4 view_pos = inv_projection_matrix * ndc;
        view_pos /= view_pos.w;
        // Vector from the camera to the point on the far plane in view space.
        vec3 ray_dir = normalize(mat3(inv_view_matrix) * view_pos.xyz);

        // 180-degree rotation of skybox around vertical Y axis
        vec3 rotated_sky_ray = vec3(-ray_dir.x, ray_dir.y, -ray_dir.z);
        // Color of the sky in that direction
        vec3 sky = texture(texture_cubemap, rotated_sky_ray).rgb;

        // If skybox texture is not bound, use a dark night tint fallback 
        if (length(sky) < 0.001)
        {
            sky = vec3(0.02, 0.02, 0.04);
        }

        out_color = vec4(sky, 1.0);
        return;
    }

    vec4 col_data = texture(texture_color, texture_coord);
    vec3 albedo = col_data.rgb;
    float emissive = col_data.a;
    vec3 light = texture(texture_light, texture_coord).rgb;

    // Final Scene Lighting. 
    vec3 lit = albedo * light + light * 0.25;

    // lit * (1 - emissive) + albedo * 1.5 * emissive for 0 < emissive < 1
    vec3 final_color = mix(lit, albedo * 1.50, clamp(emissive, 0.0, 1.0));

    out_color = vec4(final_color, 1.0);
}
