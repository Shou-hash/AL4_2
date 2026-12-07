#include "SkinningObj.hlsl"

Texture2D<float4> tex : register(t0);
SamplerState smp : register(s0);

float4 main(VSOutput input, bool isFront : SV_IsFrontFace) : SV_TARGET
{
    if (!isFront)
    {
        input.normal = -input.normal;
    }

    float2 uv = float2(
        input.uv.x * m_uv_scale.x + m_uv_offset.x,
        input.uv.y * m_uv_scale.y + m_uv_offset.y);
    float4 texcolor = tex.Sample(smp, uv);

    const float shininess = 32.0f;
    float3 viewDir = normalize(cameraPos - input.worldpos.xyz);
    float3 ambient = m_ambient;
    float4 shadecolor = float4(ambientColor * ambient, m_alpha);

    for (int i = 0; i < DIRLIGHT_NUM; i++)
    {
        if (dirLights[i].active)
        {
            float NdotL = dot(dirLights[i].direction, input.normal);
            float3 halfVector = normalize(dirLights[i].direction + viewDir);
            float3 diffuse = pow((NdotL + m_wrap) / (1.0f + m_wrap), 2) * m_diffuse;
            float3 specular = pow(saturate(dot(input.normal, halfVector)), shininess) * m_specular;
            shadecolor.rgb += (diffuse + specular) * dirLights[i].color;
        }
    }

    for (int i = 0; i < POINTLIGHT_NUM; i++)
    {
        if (pointLights[i].active)
        {
            float3 direction = pointLights[i].position - input.worldpos.xyz;
            float distance = length(direction);
            direction = normalize(direction);

            float NdotL = dot(direction, input.normal);
            float3 halfVector = normalize(direction + viewDir);
            float normDist = saturate(distance / pointLights[i].radius);
            float factor = pow(1.0f - normDist * normDist, pointLights[i].decay);
            float3 diffuse = saturate(NdotL) * m_diffuse;
            float3 specular = pow(saturate(dot(input.normal, halfVector)), shininess) * m_specular;
            shadecolor.rgb += pointLights[i].color * pointLights[i].intensity * (diffuse + specular) * factor;
        }
    }

    for (int i = 0; i < SPOTLIGHT_NUM; i++)
    {
        if (spotLights[i].active)
        {
            float3 direction = spotLights[i].position - input.worldpos.xyz;
            float distance = length(direction);
            direction = normalize(direction);

            float distanceFactor = pow(saturate(1.0f - distance / spotLights[i].radius), spotLights[i].decay);
            float cosTheta = dot(direction, spotLights[i].direction);
            float angleFactor = smoothstep(spotLights[i].cosAngle.y, spotLights[i].cosAngle.x, cosTheta);
            float factor = distanceFactor * angleFactor;

            float NdotL = dot(direction, input.normal);
            float3 halfVector = normalize(direction + viewDir);
            float3 diffuse = pow((NdotL + m_wrap) / (1.0f + m_wrap), 2) * m_diffuse;
            float3 specular = pow(saturate(dot(input.normal, halfVector)), shininess) * m_specular;
            shadecolor.rgb += spotLights[i].color * spotLights[i].intensity * (diffuse + specular) * factor;
        }
    }

    for (int i = 0; i < CIRCLESHADOW_NUM; i++)
    {
        if (circleShadows[i].active)
        {
            float3 direction = circleShadows[i].position - input.worldpos.xyz;
            float distance = dot(direction, circleShadows[i].direction);
            float distanceFactor = saturate(
                1.0f / (circleShadows[i].atten.x + circleShadows[i].atten.y * distance +
                        circleShadows[i].atten.z * distance * distance));
            distanceFactor *= step(0, distance);

            float3 lightPos = circleShadows[i].position +
                              circleShadows[i].direction * circleShadows[i].distanceCasterLight;
            float3 L = normalize(lightPos - input.worldpos.xyz);
            float cosTheta = dot(L, circleShadows[i].direction);
            float angleFactor = smoothstep(circleShadows[i].cosAngle.y, circleShadows[i].cosAngle.x, cosTheta);
            float factor = distanceFactor * angleFactor;
            shadecolor.rgb -= factor;
        }
    }

    return shadecolor * texcolor * color;
}