#pragma geometry GSMain
#pragma target 5.0

// K42：将 1 个输入点扩展为覆盖整个 NDC 的全屏三角形，透传来自 VS 的颜色
// 字段顺序与 SPIRV-Cross 生成的 VS 输出 / PS 输入（TEXCOORD0 在 SV_POSITION 之前）对齐

struct GSIn
{
    float4 vsColor  : TEXCOORD0;
    float4 position : SV_POSITION;
};

[maxvertexcount(3)]
void GSMain(point GSIn input[1], inout TriangleStream<GSIn> stream)
{
    const float2 pos[3] = { float2(-1.0f, -1.0f), float2(3.0f, -1.0f), float2(-1.0f, 3.0f) };
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        GSIn o;
        o.vsColor = input[0].vsColor;
        o.position = float4(pos[i], 0.0f, 1.0f);
        stream.Append(o);
    }
    stream.RestartStrip();
}
