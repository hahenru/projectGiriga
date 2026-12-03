#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aTexCoord;

layout(push_constant) uniform Sprite2DPushConstants {
    mat4 mvp;
    vec4 color;
    vec4 uvRect; // xy = offset, zw = scale
} pc;

layout(location = 0) out vec2 vTexCoord;
layout(location = 1) out vec4 vColor;

void main() {
    gl_Position = pc.mvp * vec4(aPos, 1.0);
    vTexCoord = pc.uvRect.xy + aTexCoord * pc.uvRect.zw;
    vColor = pc.color;
}
