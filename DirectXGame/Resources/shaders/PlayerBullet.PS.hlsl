#include "PlayerBullet.hlsli"

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;

    // ビルボード面の中心からの距離 (0.0 ~ 1.0)
    float2 p = input.uv * 2.0f - 1.0f;
    float r = length(p);
    if (r > 1.0f)
    {
        discard;
    }

    // 擬似球面法線（z = sqrt(1 - r^2)）でフレネル反射とハイライトを計算
    float z = sqrt(saturate(1.0f - r * r));
    float3 normal = float3(p.x, p.y, z);
    float3 viewDir = float3(0.0f, 0.0f, 1.0f);

    // フレネル効果：中心は透明で、フチ（輪郭）ほど水色に強く光る
    float fresnel = pow(1.0f - saturate(dot(normal, viewDir)), 2.6f);
    float rimGlow = smoothstep(0.65f, 0.98f, r) * (1.0f - smoothstep(0.96f, 1.0f, r));

    // 左上の主ハイライト（ツヤ）＋右下の小さな反射ハイライト
    float spec1 = pow(saturate(dot(normal, normalize(float3(-0.45f, 0.55f, 0.70f)))), 36.0f);
    float spec2 = pow(saturate(dot(normal, normalize(float3(0.45f, -0.45f, 0.77f)))), 18.0f) * 0.45f;

    // シャボン玉特有の淡い虹色干渉（時間と角度でわずかに揺らぐ）
    float wave = sin(r * 10.0f - input.time * 4.0f + atan2(p.y, p.x) * 2.0f) * 0.5f + 0.5f;
    float3 iridescent = lerp(float3(0.45f, 0.88f, 1.0f), float3(0.75f, 0.95f, 1.0f), wave);

    float3 col = lerp(gColor.rgb, iridescent, 0.45f);
    col += float3(1.0f, 1.0f, 1.0f) * (spec1 * 1.4f + spec2 + rimGlow * 0.35f);

    // 中心は透けて背景が見え、輪郭とハイライトだけくっきり残るアルファ
    float alpha = saturate(0.10f + fresnel * 0.72f + rimGlow * 0.45f + spec1 + spec2 * 0.6f) * gColor.a;

    output.color = float4(col, alpha);
    return output;
}