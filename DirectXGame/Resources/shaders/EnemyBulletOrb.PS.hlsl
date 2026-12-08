#include "EnemyBulletOrb.hlsli"

// 2D回転
float2 Rotate2D(float2 p, float a)
{
    float c = cos(a);
    float s = sin(a);
    return float2(p.x * c - p.y * s, p.x * s + p.y * c);
}

// 滑らかなノイズ（風のゆらぎ用）
float Hash21(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float Noise2D(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash21(i);
    float b = Hash21(i + float2(1.0, 0.0));
    float c = Hash21(i + float2(0.0, 1.0));
    float d = Hash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float4 main(VSOutput input) : SV_TARGET
{
    // UVを -1.0 〜 +1.0 に変換（板の端まで気流を描けるようオーブ半径は 0.46 に設定）
    float2 uv = input.uv * 2.0 - 1.0;
    float r = length(uv);
    if (r > 1.0)
    {
        discard;
    }

    float t = time * 2.8 + seed * 10.0;
    float3 col = float3(0.0, 0.0, 0.0);
    float alpha = 0.0;

    // =========================================================
    // 1. 中央の半透明オーブ（ガラス玉のようなフレネル＋内部発光）
    // =========================================================
    const float orbRadius = 0.46;
    if (r < orbRadius)
    {
        float nr = r / orbRadius; // 0(中心) 〜 1(球の縁)
        // 擬似3D球面法線
        float nz = sqrt(saturate(1.0 - nr * nr));
        float3 normal = normalize(float3(uv / orbRadius, nz));
        float3 viewDir = float3(0.0, 0.0, 1.0);

        // フレネル反射（縁ほど濃く輝き、中心は透ける半透明感）
        float fresnel = pow(1.0 - saturate(dot(normal, viewDir)), 2.2);

        // 内部の柔らかい渦模様
        float2 swirlUV = Rotate2D(uv * 4.5, nr * 2.5 - t * 0.7);
        float innerFlow = Noise2D(swirlUV + float2(t * 0.4, -t * 0.3));

        // 左上のスペキュラハイライト（イラストのような艶感）
        float3 lightDir = normalize(float3(-0.45, 0.65, 0.6));
        float spec = pow(saturate(dot(reflect(-lightDir, normal), viewDir)), 24.0);
        float subSpec = pow(saturate(1.0 - length(uv - float2(-0.16, 0.18)) * 4.2), 3.0);

        float3 orbCol = lerp(baseColor.rgb * 0.85, glowColor, fresnel * 0.75 + innerFlow * 0.25);
        orbCol += float3(1.0, 1.0, 1.0) * (spec * 0.85 + subSpec * 0.45);

        // 中心は半透明(約0.35)、フチはくっきり(約0.92)
        float orbAlpha = lerp(0.32, 0.92, fresnel) + spec * 0.4;
        col += orbCol * orbAlpha;
        alpha = max(alpha, saturate(orbAlpha));
    }

    // オーブ外周の柔らかいオーラグロー
    float aura = exp(-pow(max(r - orbRadius * 0.85, 0.0), 2.0) * 18.0) * 0.45;
    col += baseColor.rgb * aura;
    alpha = max(alpha, aura);

    // =========================================================
    // 2. ボールの周りに巻き付く曲線の風（3本のスパイラルリボン気流）
    // =========================================================
    float angle = atan2(uv.y, uv.x); // -PI 〜 +PI
    float windAccum = 0.0;

    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        float fi = (float) i;
        // 気流ごとに軌道半径・回転速度・位相を変える
        float orbitR = orbRadius + 0.11 + fi * 0.095 + sin(angle * 2.0 - t * 1.3 + fi * 2.1) * 0.045;
        float flowAngle = angle + t * (1.35 + fi * 0.25) + fi * 2.094395;

        // 円周方向に途切れ（三日月・弧状の風）を作るマスク
        float arcWave = sin(flowAngle + sin(flowAngle * 2.0) * 0.35);
        float arcMask = smoothstep(0.05, 0.78, arcWave);

        // 気流の太さも弧の先端に向かって細くシャープにする
        float ribbonThickness = lerp(0.006, 0.032, arcMask);
        float distToRibbon = abs(r - orbitR);
        float ribbon = smoothstep(ribbonThickness, ribbonThickness * 0.15, distToRibbon) * arcMask;

        // 気流の周囲の淡い風ぼかし
        float ribbonGlow = exp(-distToRibbon * 42.0) * arcMask * 0.45;

        // 外周の気流ほど少しフェード
        float outerFade = saturate(1.15 - r);
        windAccum += (ribbon * 0.95 + ribbonGlow) * outerFade;
    }

    windAccum = saturate(windAccum);
    float3 windColor = lerp(baseColor.rgb, glowColor, 0.65);
    col += windColor * windAccum;
    alpha = saturate(alpha + windAccum * 0.9);

    if (alpha <= 0.01)
    {
        discard;
    }

    return float4(col, alpha * baseColor.a);
}