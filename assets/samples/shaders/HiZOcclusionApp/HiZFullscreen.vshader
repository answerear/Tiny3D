// HiZOcclusionApp authoritative HLSL vertex shader for fullscreen Hi-Z reduction passes.
// Cross-compiled offline by source/Tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

#pragma vertex vert
#pragma target 4.0

struct VertexInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct VertexOutput
{
    float2 uv       : TEXCOORD0;
    float4 position : SV_Position;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    output.position = float4(input.position.xy, 0.5f, 1.0f);
#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)
    // OpenGL / OpenGL ES offscreen RT: NDC y=+1 maps to texture v=1 (top)
    output.uv = float2(input.position.x * 0.5f + 0.5f, input.position.y * 0.5f + 0.5f);
#else
    // Direct3D11 / Metal offscreen RT: NDC y=+1 maps to texture v=0 (top)
    output.uv = float2(input.position.x * 0.5f + 0.5f, 0.5f - input.position.y * 0.5f);
#endif
    return output;
}
