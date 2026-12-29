#pragma vertex VSMain
#pragma target 4.0

// K32 / K43：POSITION 在 location 0，COLOR0 在 location 1

struct VSIn
{
    float3 position : POSITION;
    float4 color    : COLOR0;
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
    o.color = input.color;
    return o;
}
