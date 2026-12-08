cbuffer ShieldConstant : register(b0)
{
    float4x4 world;
    float4x4 viewProjection;
    float4 baseColor;
    float4 rimColor;
    float time;
    float castProgress; // 付与直後の波紋アニメーション (0 -> 1)
    float flashAmount; // 被弾・展開時のフラッシュ
    float seed;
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
    float2 uv : TEXCOORD;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(input.position, world);
    output.svpos = mul(worldPos, viewProjection);
    output.uv = input.texcoord;
    return output;
}