#pragma vertex VSMain
#pragma target 4.0

// K32：只读 POSITION，输出常量绿色。输入签名是 ComputeSemanticPositionColor 的前缀

struct VSIn
{
    float3 position : POSITION;
};

struct VSOut
{
    float4 position : SV_POSITION;
    float4 color    : COLOR0;
};

VSOut VSMain(VSIn input)
{
    VSOut o;
    o.position = float4(input.position, 1.0f);
    o.color = float4(0.0f, 1.0f, 0.0f, 1.0f);
    return o;
}
