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
    
    if (input.kind == 9u)
    {
        // ★ 水滴パーティクル（上が尖り下が丸いしずく型 + 透明感 + ハイライト）
        float2 p = uv;
        p.y = -p.y; // 上(-1)が尖り、下(+1)が丸い向きに補正
        // 上半分に行くほど横幅を絞ってしずく型にする
        float taper = lerp(1.0f, 2.3f, saturate((-p.y + 0.2f) * 0.85f));
        float dropDist = length(float2(p.x * taper, p.y * 0.92f - 0.08f));
        if (dropDist >= 1.0f)
        {
            discard;
        }

        float edge = smoothstep(1.0f, 0.72f, dropDist);
        float rim = smoothstep(0.55f, 0.92f, dropDist) * edge;
        float highlight = pow(saturate(1.0f - length(p - float2(-0.22f, 0.28f)) * 2.6f), 2.5f);

        float shapeAlpha = edge * (0.28f + rim * 0.55f + highlight * 0.75f);
        if (shapeAlpha <= 0.004f)
        {
            discard;
        }

        float4 finalColor = gMaterial.color * input.color;
        finalColor.rgb = lerp(finalColor.rgb, float3(1.0f, 1.0f, 1.0f), saturate(highlight * 0.85f + rim * 0.25f));
        finalColor.a *= saturate(shapeAlpha);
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