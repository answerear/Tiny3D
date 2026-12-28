#pragma vertex vert
#pragma target 4.0

cbuffer ResizeDemoCB : register(b0)
{
    float4 tint;
    float4 params; // x=angle, y=aspect, z=offsetX, w=offsetY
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
    float c = cos(params.x);
    float s = sin(params.x);
    float2 p = float2(
        input.position.x * c - input.position.y * s,
        input.position.x * s + input.position.y * c);
    p.x /= max(params.y, 0.25f);
    p.x += params.z;
    p.y += params.w;

    VertexOutput output;
    output.position = float4(p.x, p.y, input.position.z, 1.0f);
    output.uv = input.uv;
    output.color = input.color * tint;
    return output;
}
