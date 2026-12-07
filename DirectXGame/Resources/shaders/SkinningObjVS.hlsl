#include "SkinningObj.hlsl"

VSOutput main(VSInput input)
{
    // ウェイト合計が0（ボーン未割り当てのメッシュ）の場合は単位行列として扱う
    float totalWeight = input.boneWeights.x + input.boneWeights.y + input.boneWeights.z + input.boneWeights.w;

    float4 skinnedPos = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float3 skinnedNormal = float3(0.0f, 0.0f, 0.0f);

    if (totalWeight > 0.0001f)
    {
        float weights[4] = { input.boneWeights.x, input.boneWeights.y, input.boneWeights.z, input.boneWeights.w };
        uint indices[4] = { input.boneIndices.x, input.boneIndices.y, input.boneIndices.z, input.boneIndices.w };

        [unroll]
        for (int i = 0; i < 4; ++i)
        {
            if (weights[i] > 0.0f)
            {
                matrix m = boneMatrices[indices[i]];
                skinnedPos += mul(input.pos, m) * weights[i];
                skinnedNormal += mul(input.normal, (float3x3) m) * weights[i];
            }
        }
    }
    else
    {
        skinnedPos = input.pos;
        skinnedNormal = input.normal;
    }

    float4 worldPos = mul(skinnedPos, world);
    float4 worldNormal = normalize(mul(float4(skinnedNormal, 0.0f), worldInverseTranspose));

    VSOutput output;
    output.svpos = mul(worldPos, mul(view, projection));
    output.worldpos = worldPos;
    output.normal = worldNormal.xyz;
    output.uv = input.uv;
    return output;
}