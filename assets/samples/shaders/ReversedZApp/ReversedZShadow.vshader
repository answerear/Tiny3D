// ReversedZApp authoritative HLSL vertex shader for directional shadow caster pass.
// Cross-compiled offline by source/Tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

#pragma vertex vert
#pragma target 4.0

cbuffer Tiny3DPerDraw : register(b0)
{
    row_major float4x4 tiny3d_ObjectToWorld;
    row_major float4x4 tiny3d_WorldToObject;
};

cbuffer Tiny3DShadow : register(b1)
{
    row_major float4x4 tiny3d_MatrixLightSpaceVP;
};

struct VertexInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VertexOutput
{
    float4 position : SV_Position;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(tiny3d_MatrixLightSpaceVP, worldPos);
    return output;
}
