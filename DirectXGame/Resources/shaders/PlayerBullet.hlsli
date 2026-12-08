#pragma pack_matrix(row_major)

struct VertexShaderInput
{
    float4 position : POSITION;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL;
};

struct VertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float time : TEXCOORD1;
};

cbuffer BulletCB : register(b0)
{
    float4x4 gWVP;
    float4 gColor;
    float gTime;
    float3 gPad;
};