cbuffer MoonWaveConstant : register(b0)
{
    float4x4 world;
    float4x4 viewProjection;
    float4 coreColor;
    float4 waveColor;
    float time;
    float progress;
    float intensity;
    float pad;
};

struct VSOutput
{
    float4 svpos : SV_POSITION;
    float2 uv : TEXCOORD;
};

float4 main(VSOutput input) : SV_TARGET
{
    float2 uv = input.uv * 2.0 - 1.0;
    float r = length(uv);
    if (r > 1.0)
    {
        discard;
    }

    float angle = atan2(uv.y, uv.x);

    // 1. 外側へ広がる二重の月光衝撃波リング
    float ringRadius1 = lerp(0.15, 0.92, progress);
    float ringRadius2 = lerp(0.08, 0.72, progress);
    float ring1 = exp(-pow((r - ringRadius1) * 18.0, 2.0));
    float ring2 = exp(-pow((r - ringRadius2) * 24.0, 2.0)) * 0.75;

    // 2. 回転する月光の魔法陣ルーン文様（幾何学模様）
    float magicCircle = abs(sin(angle * 8.0 + time * 2.5)) * abs(cos(angle * 4.0 - time * 1.8));
    float runeBand = smoothstep(0.14, 0.0, abs(r - ringRadius2)) * magicCircle;

    // 3. 三日月型の光輪（月のボスらしい意匠）
    float crescentMask = smoothstep(-0.2, 0.6, cos(angle - time * 1.5));
    float crescentRing = exp(-pow((r - ringRadius1 * 0.95) * 14.0, 2.0)) * crescentMask;

    // 4. 中心から放射状に伸びる月光レイ
    float rays = pow(saturate(sin(angle * 12.0 - time * 3.0) * 0.5 + 0.5), 6.0);
    float rayGlow = rays * smoothstep(ringRadius1, 0.05, r) * 0.45;

    float fade = sin(saturate(progress) * 3.14159265); // 滑らかに現れて消える
    float energy = (ring1 + ring2 + runeBand * 1.1 + crescentRing * 0.9 + rayGlow) * fade * intensity;

    float3 col = lerp(waveColor.rgb, coreColor.rgb, saturate(ring1 + crescentRing));
    float alpha = saturate(energy) * waveColor.a;

    if (alpha <= 0.01)
    {
        discard;
    }

    return float4(col * energy, alpha);
}