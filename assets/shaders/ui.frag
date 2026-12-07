#version 450

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 FragColor;

layout(set = 0, binding = 0) uniform sampler2D uTexture;

layout(push_constant) uniform UIPush {
    vec4 rect;
    vec4 color;
    vec4 params; // x = renderMode (0=純色, 1=字體單通道R, 2=RGBA貼圖, 3=圓角矩形/膠囊/圓形SDF, 4=打勾SDF), y = 半徑或線寬
} pc;

float sdSegment(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

void main() {
    int mode = int(pc.params.x + 0.5);
    if (mode == 1) {
        float alpha = texture(uTexture, vTexCoord).r;
        FragColor = vec4(pc.color.rgb, alpha * pc.color.a);
    } else if (mode == 2) {
        FragColor = texture(uTexture, vTexCoord) * pc.color;
    } else if (mode == 3) {
        // 平面圓角矩形 / 膠囊 / 圓形 SDF（反鋸齒、無立體感）
        vec2 halfSize = pc.rect.zw * 0.5;
        vec2 p = (vTexCoord - vec2(0.5)) * pc.rect.zw;
        float r = clamp(pc.params.y, 0.0, min(halfSize.x, halfSize.y));
        vec2 q = abs(p) - (halfSize - vec2(r));
        float dist = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
        float aa = max(fwidth(dist), 0.75);
        float alpha = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
        FragColor = vec4(pc.color.rgb, pc.color.a * alpha);
    } else if (mode == 4) {
        // 平面打勾符號 SDF
        vec2 p = vTexCoord * pc.rect.zw;
        vec2 a = vec2(0.20, 0.53) * pc.rect.zw;
        vec2 b = vec2(0.42, 0.75) * pc.rect.zw;
        vec2 c = vec2(0.80, 0.27) * pc.rect.zw;
        float d = min(sdSegment(p, a, b), sdSegment(p, b, c));
        float halfStroke = max(pc.params.y * 0.5, 1.0);
        float dist = d - halfStroke;
        float aa = max(fwidth(dist), 0.75);
        float alpha = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
        FragColor = vec4(pc.color.rgb, pc.color.a * alpha);
    } else {
        FragColor = pc.color;
    }
}