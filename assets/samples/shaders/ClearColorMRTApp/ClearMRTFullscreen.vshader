// ClearColorMRTApp authoritative HLSL vertex shader for fullscreen WBOIT resolve and present passes.
// Cross-compiled offline by source/Tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

#pragma vertex vert
#pragma target 4.0

struct VertexInput
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float4 color    : COLOR;
};

struct FullscreenVSOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD0;
};

FullscreenVSOut vert(VertexInput input)
{
    FullscreenVSOut o;
    o.position = float4(input.position.xy, 0.5f, 1.0f);
#if defined(TINY3D_OPENGL) || defined(TINY3D_OPENGLES)
    // OpenGL / OpenGL ES offscreen RT: NDC y=+1 maps to texture v=1 (top)
    o.uv = float2(input.position.x * 0.5f + 0.5f, input.position.y * 0.5f + 0.5f);
#else
    // Direct3D11 / Metal offscreen RT: NDC y=+1 maps to texture v=0 (top)
    o.uv = float2(input.position.x * 0.5f + 0.5f, 0.5f - input.position.y * 0.5f);
#endif
    return o;
}
