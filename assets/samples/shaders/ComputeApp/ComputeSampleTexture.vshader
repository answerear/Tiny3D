#pragma vertex VSMain
#pragma target 4.0

// K18 / K42：全屏三角形 VS，在 VS 中采样 t0 / s0 中心并透传给后续阶段

Texture2D vsTex : register(t0);
SamplerState samplervsTex : register(s0);

struct VSIn
{
    float3 position : POSITION;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 vsColor  : TEXCOORD0;
};

VertexOutput VSMain(VSIn input)
{
    VertexOutput o;
    o.position = float4(input.position, 1.0f);
    o.vsColor = vsTex.SampleLevel(samplervsTex, float2(0.5f, 0.5f), 0.0f);
    return o;
}
