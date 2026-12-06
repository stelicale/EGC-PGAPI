#version 330

// Deferred Lighting Pass Shader
// Computes Phong diffuse and Blinn-Phong specular for car spotlight headlights.
// Uses Lab 8 quadratic spotlight cone attenuation and distance falloff.

uniform sampler2D texture_position;
uniform sampler2D texture_normal;
uniform sampler2D texture_spot_shadow; // Depth map rendered from the car's front headlight perspective

uniform ivec2 resolution;
uniform vec3 eye_position;
uniform vec3 light_position;
uniform vec3 light_direction;
uniform vec3 light_color;
uniform float light_radius;
uniform float cutoff_angle;

uniform int use_spot_shadow;           // 1 if shadow map is active for this nearby car, 0 otherwise
uniform mat4 spot_light_space;         // LightProjection * LightView matrix for this car's headlights

layout(location = 0) out vec4 out_color;

const vec3 LD = vec3(1.20);             // Diffuse reflection factor
const vec3 LS = vec3(0.80);             // Specular reflection factor
const float SHININESS = 32.0;

// Shared 3x3 PCF shadow lookup implemented in ShadowCommon.FS.glsl
float sampleShadowPCF(sampler2D shadowMap, vec4 fragPosLightSpace, vec3 normal, vec3 lightDir, float maxBias, float minBias);

void main()
{
    vec2 tex_coord = gl_FragCoord.xy / vec2(resolution);

    // take the world position and normal of the current pixel from the g-buffer
    vec4 pos_data = texture(texture_position, tex_coord);
    vec3 w_pos = pos_data.xyz;

    // Discard background / sky pixels
    if (pos_data.w < 0.5)
    {
        discard;
    }

    vec3 w_norm = normalize(texture(texture_normal, tex_coord).xyz);

    vec3 to_light = light_position - w_pos;
    float dist = length(to_light);

    if (dist >= light_radius)
    {
        discard;
    }

    vec3 L = normalize(to_light); // Direction from surface to light

    // Vector from light to surface is -L
    vec3 spot_dir = normalize(light_direction);
    float cos_theta = dot(-L, spot_dir);
    float cos_cutoff = cos(cutoff_angle);

    if (cos_theta <= cos_cutoff)
    {
        discard;
    }

    // Spotlight smooth cone falloff
    float spot_factor = (cos_theta - cos_cutoff) / (1.0 - cos_cutoff);
    spot_factor = pow(spot_factor, 1.5);

    // Distance attenuation
    float dist_att = clamp(1.0 - dist / light_radius, 0.0, 1.0);
    dist_att = dist_att * dist_att;

    // Diffuse component (with soft wrapping so headlights illuminate road and curbs)
    float dot_diffuse = max(dot(w_norm, L), 0.0);
    float diffuse_factor = 0.30 + 0.70 * dot_diffuse;

    // Specular component (Blinn-Phong)
    vec3 V = normalize(eye_position - w_pos);
    vec3 H = normalize(L + V);
    float specular = pow(max(dot(w_norm, H), 0.0), SHININESS);

    // Attenuate headlight beam by shadow map if enabled for this car
    float shadow = (use_spot_shadow == 1)
        ? sampleShadowPCF(texture_spot_shadow, spot_light_space * vec4(w_pos, 1.0), w_norm, L, 0.0025, 0.0005)
        : 0.0;

    // Shorter and moderate intensity spotlight beam (blocked by shadows)
    vec3 light_acc = (1.0 - shadow) * spot_factor * dist_att * (diffuse_factor * LD + specular * LS) * light_color * 1.5;
    out_color = vec4(light_acc, 1.0);
}
