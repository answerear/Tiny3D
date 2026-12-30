#pragma vertex VSMain
#pragma target 4.0

// 粒子视觉轨道 CPU 回退绘制 VS（逐实例顶点属性）

cbuffer DrawParams : register(b0)
{
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gViewProj;
    float4 gMode;
};

struct VSIn
{
    float3 position : POSITION;
    float  life     : TEXCOORD0;
    float3 velocity : TEXCOORD1;
    float  size     : TEXCOORD2;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float4 color    : COLOR0;
};

VertexOutput VSMain(VSIn input, uint vid : SV_VertexID)
{
    static const float2 kCorners[6] =
    {
        float2(-1.0f, -1.0f),
        float2( 1.0f, -1.0f),
        float2( 1.0f,  1.0f),
        float2(-1.0f, -1.0f),
        float2( 1.0f,  1.0f),
        float2(-1.0f,  1.0f)
    };

    float2 corner = kCorners[vid % 6];
    float3 camRight = float3(gView._11, gView._12, gView._13);
    float3 camUp    = float3(gView._21, gView._22, gView._23);
    float3 world = input.position + (camRight * corner.x + camUp * corner.y) * input.size;

    VertexOutput o;
    o.position = mul(gViewProj, float4(world, 1.0f));
    float t = saturate(input.life * 0.25f);
    o.color = float4(t, 0.6f, 1.0f - t, 1.0f);
    return o;
}
