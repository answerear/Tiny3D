// Shared HLSL lighting and glass helpers for bar-scene samples (ClearColorMRTApp / OITApp).
// Included by authoritative .pshader sources cross-compiled offline via scc.

#ifndef TINY3D_BAR_SCENE_COMMON_CGINC
#define TINY3D_BAR_SCENE_COMMON_CGINC

cbuffer Tiny3DCameraParams : register(b0)
{
    float4 tiny3d_CameraWorldPos;
};

cbuffer Tiny3DLighting : register(b1)
{
    float4 tiny3d_AmbientLight;
    float4 tiny3d_PointLightColor[4];
    float4 tiny3d_PointLightPos[4];
    float4 tiny3d_PointLightAttenuation[4];
};

struct BarPSInput
{
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float4 color    : TEXCOORD2;
    float4 position : SV_POSITION;
};

void barShade(float3 world, float3 n, out float3 diffuse, out float3 specular)
{
    float3 v = normalize(tiny3d_CameraWorldPos.xyz - world);
    diffuse = tiny3d_AmbientLight.rgb;
    specular = float3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        float3 l = tiny3d_PointLightPos[i].xyz - world;
        float dist = max(length(l), 0.001f);
        l /= dist;
        float4 att = tiny3d_PointLightAttenuation[i];
        float atten = 1.0f / max(att.x + att.y * dist + att.z * dist * dist, 0.001f);
        float ndl = saturate(dot(n, l));
        float3 lcol = tiny3d_PointLightColor[i].rgb * tiny3d_PointLightColor[i].a;
        diffuse += lcol * ndl * atten;
        float ndh = saturate(dot(n, normalize(l + v)));
        specular += tiny3d_PointLightColor[i].rgb * tiny3d_PointLightPos[i].w * pow(ndh, 48.0f) * ndl * atten;
    }
}

float3 barFacing(BarPSInput input)
{
    float3 n = normalize(input.normal);
    return dot(n, tiny3d_CameraWorldPos.xyz - input.world) < 0.0f ? -n : n;
}

float3 barTransmittance(BarPSInput input)
{
    float ripple = 0.95f + 0.05f * sin(input.world.x * 41.0f + 1.5f * sin(input.world.y * 7.0f));
    return saturate(input.color.rgb * ripple);
}

float3 barReflection(BarPSInput input, float3 n)
{
    float f = 1.0f - abs(dot(n, normalize(tiny3d_CameraWorldPos.xyz - input.world)));
    return float3(0.5f, 0.4f, 0.32f) * (f * f * f);
}

float4 barComputeGlassColor(BarPSInput input)
{
    float3 n = barFacing(input);
    float3 v = normalize(tiny3d_CameraWorldPos.xyz - input.world);
    float3 diffuse;
    float3 specular;
    barShade(input.world, n, diffuse, specular);
    float f = 1.0f - abs(dot(n, v));
    float fresnel = f * f * f;
    float3 rgb = input.color.rgb * diffuse + specular * 0.9f + float3(0.5f, 0.4f, 0.32f) * fresnel;
    return float4(rgb, saturate(input.color.a + 0.5f * fresnel));
}

#endif // TINY3D_BAR_SCENE_COMMON_CGINC
