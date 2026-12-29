// HiZOcclusionApp authoritative HLSL vertex shader for 3D harbor scene geometry.
// Cross-compiled offline by source/Tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

#pragma vertex vert
#pragma target 4.0

cbuffer Tiny3DPerDraw : register(b0)
{
    row_major float4x4 tiny3d_ObjectToWorld;
    row_major float4x4 tiny3d_WorldToObject;
};

cbuffer Tiny3DPerFrame : register(b1)
{
    row_major float4x4 tiny3d_MatrixV;
    row_major float4x4 tiny3d_MatrixP;
    row_major float4x4 tiny3d_MatrixVP;
};

struct VertexInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VertexOutput
{
    float2 uv          : TEXCOORD0;
    float3 worldPos    : TEXCOORD1;
    float3 worldNormal : TEXCOORD2;
    float4 clipPos     : TEXCOORD3;
    float  viewDepth   : TEXCOORD4;
    float4 position    : SV_Position;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    float4 viewPos  = mul(tiny3d_MatrixV, worldPos);
    float4 clipPos  = mul(tiny3d_MatrixVP, worldPos);
    output.position    = clipPos;
    output.clipPos     = clipPos;
    output.worldPos    = worldPos.xyz;
    output.worldNormal = normalize(mul(tiny3d_ObjectToWorld, float4(input.normal, 0.0f)).xyz);
    output.uv          = input.uv;
    output.viewDepth   = abs(viewPos.z);
    return output;
}
