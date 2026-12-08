cbuffer ShieldConstant : register(b0)
{
    float4x4 world;
    float4x4 viewProjection;
    float4 baseColor;
    float4 rimColor;
    float time;
    float castProgress;
    float flashAmount;
    float seed;
};

struct VSOutput
{
    float4 svpos : SV_POSITION;
    float2 uv : TEXCOORD;
};

// 六角形ハニカムグリッド距離関数
float HexGrid(float2 p)
{
    p *= float2(1.0, 1.73205);
    float2 a = fmod(p, float2(1.0, 1.73205)) - float2(0.5, 0.866025);
    float2 b = fmod(p - float2(0.5, 0.866025), float2(1.0, 1.73205)) - float2(0.5, 0.866025);
    float2 gv = (dot(a, a) < dot(b, b)) ? a : b;
    float2 ap = abs(gv);
    float d = max(dot(ap, normalize(float2(1.0, 1.73205))), ap.x);
    return smoothstep(0.42, 0.49, d);
}

float4 main(VSOutput input) : SV_TARGET
{
    float2 uv = input.uv * 2.0 - 1.0;
    float r = length(uv);
    if (r > 1.0)
    {
        discard;
    }

    // 擬似3D球面法線（フレネル反射用）
    float nz = sqrt(saturate(1.0 - r * r));
    float3 normal = normalize(float3(uv, nz));
    float3 viewDir = float3(0.0, 0.0, 1.0);

    // 縁に向かって強く光るフレネル膜（中心は透けて中の敵星が見える）
    float fresnel = pow(1.0 - saturate(dot(normal, viewDir)), 2.1);

    // 球面歪みUVで六角形エネルギーパターンを生成
    float2 sphereUV = uv / (nz + 0.45) * 3.8 + float2(time * 0.35, -time * 0.25 + seed);
    float hexLine = HexGrid(sphereUV);

    // 上から下へ走るエネルギー走査波
    float scanWave = pow(saturate(sin(uv.y * 5.0 - time * 4.5 + seed * 6.0) * 0.5 + 0.5), 4.0);

    // 月からシールドが付与された瞬間のリング波紋
    float castRing = exp(-pow((r - castProgress) * 9.0, 2.0)) * (1.0 - castProgress);

    // 外周エッジのシャープな発光リング
    float outerRim = smoothstep(0.78, 0.97, r) * smoothstep(1.0, 0.96, r);

    float3 col = lerp(baseColor.rgb, rimColor.rgb, fresnel * 0.8 + hexLine * 0.35);
    col += rimColor.rgb * (outerRim * 0.9 + scanWave * 0.35 + castRing * 1.4);
    col += float3(1.0, 1.0, 1.0) * flashAmount * 0.75;

    // 中心は薄く半透明(0.14)、フチと六角模様・リングはくっきり半透明
    float alpha = lerp(0.14, 0.78, fresnel);
    alpha += hexLine * (0.18 + fresnel * 0.35);
    alpha += outerRim * 0.65 + scanWave * 0.15 + castRing * 0.75 + flashAmount * 0.4;
    alpha = saturate(alpha) * baseColor.a;

    if (alpha <= 0.01)
    {
        discard;
    }

    return float4(col, alpha);
}