cbuffer MoonWaveConstant : register(b0)
{
    float4x4 world;
    float4x4 viewProjection;
    float4 coreColor;
    float4 waveColor;
    float time;
    float progress; // 0.0(発動開始) -> 1.0(拡散完了)
    float intensity;
    float pad;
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