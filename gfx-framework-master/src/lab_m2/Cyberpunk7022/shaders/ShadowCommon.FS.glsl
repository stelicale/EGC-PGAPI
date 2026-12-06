#version 330

// Shared Shadow Mapping Utility
// Evaluates 3x3 Percentage Closer Filtering (PCF) against a depth shadow map.
// Returns a shadow factor in [0.0, 1.0]: 0.0 = fully lit, 1.0 = fully in shadow.
float sampleShadowPCF(sampler2D shadowMap, vec4 fragPosLightSpace, vec3 normal, vec3 lightDir, float maxBias, float minBias)
{
    // Perspective divide converts clip-space coordinates to NDC [-1, 1]
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;

    // Map NDC [-1, 1] to texture UV & depth range [0, 1]
    projCoords = projCoords * 0.5 + 0.5;

    // Fragments outside the light's frustum (or behind near/far planes) receive no shadow
    if (projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0 ||
        projCoords.z < 0.0 || projCoords.z > 1.0)
    {
        return 0.0;
    }

    // Adaptive slope bias prevents self-shadowing artifacts (shadow acne) on angled surfaces
    float bias = max(maxBias * (1.0 - dot(normal, lightDir)), minBias);

    // Sample a 3x3 grid of neighboring texels to soften jagged shadow edges
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(shadowMap, 0);
    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float closestDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - bias > closestDepth) ? 1.0 : 0.0;
        }
    }

    // Average the 9 samples to produce smooth edge transitions
    return shadow / 9.0;
}
