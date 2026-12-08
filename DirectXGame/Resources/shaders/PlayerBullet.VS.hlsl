#include "PlayerBullet.hlsli"

VertexShaderOutput main(VertexShaderInput input)
{
    VertexShaderOutput output;
    // 進行にあわせてわずかにぷるぷる脈動する泡の頂点変形
    float wobble = 1.0f + 0.06f * sin(gTime * 14.0f + input.position.y * 5.0f + input.position.x * 4.0f);
    float4 pos = float4(input.position.xyz * wobble, 1.0f);

    output.position = mul(pos, gWVP);
    output.uv = input.texcoord;
    output.time = gTime;
    return output;
}