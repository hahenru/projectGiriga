#version 450

layout(location = 0) in vec3 vWorldNormal;
layout(location = 1) in vec3 vColor;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 N = normalize(vWorldNormal);
    vec3 lightDir = normalize(vec3(0.45, 0.85, 0.55));
    float diff = max(dot(N, lightDir), 0.0);

    // 簡易半球環境光 + 方向光
    float hemi = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 ambient = mix(vec3(0.14, 0.16, 0.22), vec3(0.32, 0.36, 0.44), hemi);
    vec3 color = vColor * (ambient + vec3(0.85) * diff);

    outColor = vec4(color, 1.0);
}
