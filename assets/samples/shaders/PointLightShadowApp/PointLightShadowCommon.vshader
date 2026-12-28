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
    float3 color    : COLOR;
};

struct VertexOutput
{
    float3 worldPos    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 color       : TEXCOORD2;
    float4 position    : SV_POSITION;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(input.position, 1.0f));
    output.position = mul(tiny3d_MatrixVP, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = mul(tiny3d_ObjectToWorld, float4(input.normal, 0.0f)).xyz;
    output.color = input.color;
    return output;
}
