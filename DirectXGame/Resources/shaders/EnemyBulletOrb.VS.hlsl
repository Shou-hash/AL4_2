#include "EnemyBulletOrb.hlsli"

VSOutput main(VSInput input)
{
    VSOutput output;
    float4 worldPos = mul(input.position, world);
    output.svpos = mul(worldPos, viewProjection);
    output.uv = input.texcoord;
    return output;
}