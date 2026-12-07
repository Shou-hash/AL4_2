#pragma pack_matrix(row_major)

cbuffer WorldTransform : register(b0)
{
    matrix world;
    matrix worldInverseTranspose;
};

cbuffer ViewProjection : register(b1)
{
    matrix view;
    matrix projection;
    float3 cameraPos;
};

cbuffer Material : register(b2)
{
    float3 m_ambient : packoffset(c0);
    float3 m_diffuse : packoffset(c1);
    float3 m_specular : packoffset(c2);
    float m_alpha : packoffset(c2.w);
    float3 m_uv_scale : packoffset(c3);
    float m_wrap : packoffset(c3.w);
    float3 m_uv_offset : packoffset(c4);
}

static const int DIRLIGHT_NUM = 3;
struct DirLight
{
    float3 direction;
    float3 color;
    uint active;
};

static const int POINTLIGHT_NUM = 10;
struct PointLight
{
    float3 color;
    float intensity;
    float3 position;
    float radius;
    float decay;
    uint active;
};

static const int SPOTLIGHT_NUM = 3;
struct SpotLight
{
    float3 color;
    float intensity;
    float3 position;
    float radius;
    float3 direction;
    float decay;
    float2 cosAngle;
    uint active;
};

static const int CIRCLESHADOW_NUM = 3;
struct CircleShadow
{
    float3 direction;
    float3 position;
    float distanceCasterLight;
    float3 atten;
    float2 cosAngle;
    uint active;
};

cbuffer LightGroup : register(b3)
{
    float3 ambientColor;
    DirLight dirLights[DIRLIGHT_NUM];
    PointLight pointLights[POINTLIGHT_NUM];
    SpotLight spotLights[SPOTLIGHT_NUM];
    CircleShadow circleShadows[CIRCLESHADOW_NUM];
}

cbuffer ObjectColor : register(b4)
{
    float4 color;
}

// スキニング用ボーン行列パレット（最大128ボーン）
static const int MAX_BONES = 128;
cbuffer Skinning : register(b5)
{
    matrix boneMatrices[MAX_BONES];
}

struct VSInput
{
    float4 pos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
    uint4 boneIndices : BONEINDICES;
    float4 boneWeights : BONEWEIGHTS;
};

struct VSOutput
{
    float4 svpos : SV_POSITION;
    float4 worldpos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
};