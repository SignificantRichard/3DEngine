#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(set = 1, binding = 0) uniform VertexUniforms {
    mat4 mvp;
    mat4 model;
    mat4 lightSpaceMatrix;
};

layout(location = 0) out vec3 outNormal;
layout(location = 1) out vec2 outUv;
layout(location = 2) out vec4 outLightSpacePos;

void main() {
    vec4 worldPos = model * vec4(inPos, 1.0);
    outNormal = mat3(model) * inNormal;
    outUv = inUv;
    outLightSpacePos = lightSpaceMatrix * worldPos;
    gl_Position = mvp * vec4(inPos, 1.0);
}
