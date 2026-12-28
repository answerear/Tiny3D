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
    float3 normal   : NORMAL;
    float3 color    : COLOR;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float3 world    : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 color    : TEXCOORD2;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(tiny3d_MatrixVP, worldPos);
    output.world = worldPos.xyz;
    output.normal = mul((float3x3)tiny3d_ObjectToWorld, input.normal);
    output.color = input.color;
    return output;
}
