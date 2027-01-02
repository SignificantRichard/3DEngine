#version 450

layout(location = 0) in vec3 inNormal;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inLightSpacePos;

layout(set = 2, binding = 0) uniform sampler2D albedoTex;
layout(set = 2, binding = 1) uniform sampler2DShadow shadowTex;

layout(set = 3, binding = 0) uniform FragmentUniforms {
    vec3 lightDir;
    float ambient;
    float alpha;
    float _pad[3];
};

layout(location = 0) out vec4 outColor;

float computeShadow(vec4 lightSpacePos, vec3 normal, vec3 L) {
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    vec2 uv = vec2(projCoords.x * 0.5 + 0.5, 0.5 - projCoords.y * 0.5);
    float currentDepth = projCoords.z;

    if (currentDepth > 1.0 || uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return 1.0;
    }

    float bias = max(0.004 * (1.0 - dot(normal, L)), 0.0005);
    vec2 texelSize = 1.0 / vec2(textureSize(shadowTex, 0));

    float shadow = 0.0;
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            shadow += texture(shadowTex, vec3(uv + vec2(x, y) * texelSize, currentDepth - bias));
        }
    }
    return shadow / 9.0;
}

void main() {
    vec3 N = normalize(inNormal);
    vec3 L = normalize(lightDir);
    float diff = max(dot(N, L), 0.0);
    float shadow = computeShadow(inLightSpacePos, N, L);

    vec4 texColor = texture(albedoTex, inUv);
    vec3 lighting = vec3(ambient) + diff * shadow;
    outColor = vec4(texColor.rgb * lighting, texColor.a * alpha);
}
