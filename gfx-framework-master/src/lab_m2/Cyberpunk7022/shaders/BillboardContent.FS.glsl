#version 330

// BillboardContent Fragment Shader (Direct 3D & 2D Sub-scene Rendering)

in vec3 frag_pos;
in vec3 frag_normal;
in vec2 frag_uv;

uniform vec3 object_color;
uniform vec3 light_pos;
uniform vec3 eye_pos;
uniform int is_flat;       // 1 - flat (2D), 0 - 3D Blinn-Phong
uniform sampler2D u_texture;
uniform int use_texture;   // 1 - sample u_texture, 0 - solid object_color

layout(location = 0) out vec4 out_color;

void main()
{
    vec3 base_color = (use_texture == 1) ? texture(u_texture, frag_uv).rgb : object_color;

    // If flat mode is requested, output pure saturated base color with alpha = 1.0
    if (is_flat == 1)
    {
        out_color = vec4(base_color, 1.0);
        return;
    }

    vec3 N = normalize(frag_normal);
    vec3 L = normalize(light_pos - frag_pos);
    vec3 V = normalize(eye_pos - frag_pos);
    vec3 H = normalize(L + V);

    float diff = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, H), 0.0), 32.0);

    vec3 ambient = 0.25 * base_color;
    vec3 diffuse = 0.65 * diff * base_color;
    vec3 specular = 0.40 * spec * vec3(1.0);

    out_color = vec4(ambient + diffuse + specular, 1.0);
}
