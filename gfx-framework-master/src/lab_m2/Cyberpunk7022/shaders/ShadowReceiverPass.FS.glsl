#version 330

// Renders the 3D showcase billboard scene

in vec3 frag_pos;
in vec3 frag_normal;
in vec4 frag_pos_light_space;

uniform sampler2D shadow_map;
uniform vec3 object_color;
uniform vec3 light_pos;
uniform vec3 eye_pos;

layout(location = 0) out vec4 out_color;

// Shared 3x3 PCF shadow lookup implemented in ShadowCommon.FS.glsl
float sampleShadowPCF(sampler2D shadowMap, vec4 fragPosLightSpace, vec3 normal, vec3 lightDir, float maxBias, float minBias);

void main()
{
    vec3 N = normalize(frag_normal);
    vec3 L = normalize(light_pos - frag_pos);
    vec3 V = normalize(eye_pos - frag_pos);
    vec3 H = normalize(L + V);

    // Evaluate shadow factor from the directional side light (0.0 = lit, 1.0 = shadowed)
    float shadow = sampleShadowPCF(shadow_map, frag_pos_light_space, N, L, 0.005, 0.0015);

    // Ambient term (subtle ambient to emphasize depth and shadow contrast)
    vec3 ambient = 0.18 * object_color;

    // matte term with Lambertian cosine law
    float diff = max(dot(N, L), 0.0);
    vec3 diffuse = 0.72 * diff * object_color;

    // gloss term with Blinn-Phong highlight
    float spec = pow(max(dot(N, H), 0.0), 32.0);
    vec3 specular = 0.45 * spec * vec3(1.0);

    // Shadow attenuates diffuse and specular, accentuating 3D curves and depth
    vec3 final_color = ambient + (1.0 - shadow * 0.85) * (diffuse + specular);

    out_color = vec4(final_color, 1.0);
}
