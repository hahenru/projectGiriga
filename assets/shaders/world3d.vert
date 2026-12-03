#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;

layout(push_constant) uniform World3DPushConstants {
    mat4 mvp;
    mat4 model;
} pc;

layout(location = 0) out vec3 vWorldNormal;
layout(location = 1) out vec3 vColor;

void main() {
    gl_Position = pc.mvp * vec4(aPos, 1.0);
    vWorldNormal = mat3(pc.model) * aNormal;
    vColor = aColor;
}
