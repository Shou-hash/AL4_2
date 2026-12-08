#pragma pack_matrix(row_major)

cbuffer OrbConstant : register(b0)
{
    float4x4 world;
    float4x4 viewProjection;
    float4 baseColor; // rgb: 弾の色（黄・オレンジ・うすい緑）, a: 全体不透明度
    float3 glowColor; // ハイライト・風の明るい芯の色
    float time; // 経過時間（風の回転アニメーション用）
    float seed; // 弾ごとの個体差シード
    float3 pad;
};

struct VSInput
{
    float4 position : POSITION;
    float3 normal : NORMAL;
    float2 texcoord : TEXCOORD;
};

struct VSOutput
{
    float4 svpos : SV_POSITION;
    float2 uv : TEXCOORD0;
};