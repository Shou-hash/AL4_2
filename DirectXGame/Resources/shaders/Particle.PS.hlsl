#include "Particle.hlsli"

ConstantBuffer<Material> gMaterial : register(b0);
Texture2D<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

// 5芒星の符号付き距離関数（SDF: 負なら星の内側）
float sdStar5(float2 p, float r, float rf)
{
    const float2 k1 = float2(0.809016994375f, -0.587785252292f);
    const float2 k2 = float2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0f * max(dot(k1, p), 0.0f) * k1;
    p -= 2.0f * max(dot(k2, p), 0.0f) * k2;
    p.x = abs(p.x);
    p.y -= r;
    float2 ba = rf * float2(-k1.y, k1.x) - float2(0.0f, 1.0f);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0f, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;

    float2 uv = input.texcoord * 2.0f - 1.0f; // -1 ~ 1
    float dist = length(uv);
    if (dist >= 1.0f)
    {
        discard;
    }

    float4 tex = gTexture.Sample(gSampler, input.texcoord);

    if (input.kind == 8u)
    {
        // ★ 星形パーティクル（5芒星 + 外周の淡いグロー + 白い芯）
        float dStar = sdStar5(uv, 0.72f, 0.42f);
        float starMask = smoothstep(0.06f, -0.04f, dStar);
        float starGlow = exp(-max(dStar, 0.0f) * 9.0f) * 0.55f;
        float centerSpark = pow(saturate(1.0f - dist * 1.6f), 3.0f);

        float shapeAlpha = saturate(starMask + starGlow);
        if (shapeAlpha <= 0.004f)
        {
            discard;
        }

        float4 finalColor = gMaterial.color * input.color;
        // 中心が白く輝き、外側は弾と同系色になるグラデーション
        finalColor.rgb = lerp(finalColor.rgb, float3(1.0f, 1.0f, 1.0f), saturate(centerSpark * 0.75f + starMask * 0.25f));
        finalColor.a *= shapeAlpha;
        output.color = finalColor;
        return output;
    }

    // 従来のソフトな丸粒（kind == 7）
    float core = pow(saturate(1.0f - dist), 2.5f);
    float glow = exp(-dist * dist * 6.0f);
    float shapeAlpha = saturate(core * 0.55f + glow * 0.35f);
    float3 shade = lerp(float3(0.95f, 0.95f, 0.95f), float3(1.05f, 1.05f, 1.05f), glow);

    if (shapeAlpha * tex.a <= 0.004f)
    {
        discard;
    }

    float4 finalColor = gMaterial.color * input.color;
    finalColor.rgb *= tex.rgb * shade;
    finalColor.a *= saturate(shapeAlpha) * tex.a;
    output.color = finalColor;
    return output;
}