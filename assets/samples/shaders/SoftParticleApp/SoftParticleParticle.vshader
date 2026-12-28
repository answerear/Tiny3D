// SoftParticleApp authoritative HLSL vertex shader for soft particle billboards.
// Cross-compiled offline by tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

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
    row_major float4x4 tiny3d_MatrixLightSpaceVP;
};

struct VertexInput
{
    float3 position : POSITION;
    float4 color    : COLOR;
    float3 params   : TEXCOORD0;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 color    : TEXCOORD0;
    float3 params   : TEXCOORD1;
    float  viewZ    : TEXCOORD2;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput o;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    o.position = mul(tiny3d_MatrixVP, worldPos);
    o.color = input.color;
    o.params = input.params;
    o.viewZ = o.position.w;
    return o;
}
