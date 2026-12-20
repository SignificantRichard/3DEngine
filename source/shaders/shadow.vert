#version 450

layout(location = 0) in vec3 inPos;

layout(set = 1, binding = 0) uniform ShadowUniforms {
    mat4 lightMvp;
};

void main() {
    gl_Position = lightMvp * vec4(inPos, 1.0);
}
