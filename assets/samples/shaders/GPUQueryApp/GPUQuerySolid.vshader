#pragma vertex vert
#pragma target 4.0

cbuffer GPUQueryCB : register(b0)
{
    float4 tint;
    float4 params; // x=workIters, y=time, z=offsetX, w=offsetY
};

struct VertexInput
{
    float3 position : POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    output.position = float4(
        input.position.x + params.z,
        input.position.y + params.w,
        input.position.z,
        1.0f);
    output.uv = input.uv;
    output.color = input.color * tint;
    return output;
}
