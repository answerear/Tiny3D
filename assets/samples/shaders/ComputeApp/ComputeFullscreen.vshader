#pragma vertex VSMain
#pragma target 4.0

// ComputeApp 通用全屏三角形 VS

struct VSIn
{
    float3 position : POSITION;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
};

VertexOutput VSMain(VSIn input)
{
    VertexOutput o;
    o.position = float4(input.position, 1.0f);
    return o;
}
