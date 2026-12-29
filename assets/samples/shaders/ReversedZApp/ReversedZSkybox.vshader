// ReversedZApp authoritative HLSL vertex shader for Standard-Z / Reversed-Z atmospheric skybox.
// Cross-compiled offline by source/Tools/SampleShaderEmbedder/generate_sample_shaders.py via scc.

#pragma vertex vert
#pragma target 4.0

cbuffer Tiny3DSkybox : register(b0)
{
    row_major float4x4 tiny3d_MatrixInvVP;
};

cbuffer tiny3d_CameraParams : register(b1)
{
    float4 tiny3d_CameraWorldPos;
};

cbuffer tiny3d_ProjectionParamsCB : register(b2)
{
    float4 tiny3d_ProjectionParams;
};

struct VertexInput
{
    float3 position : POSITION;
};

struct VertexOutput
{
    float3 direction : TEXCOORD0;
    float4 position  : SV_Position;
};

VertexOutput vert(VertexInput input)
{
    VertexOutput output;
    float farZ = (tiny3d_ProjectionParams.z > 0.5f) ? 0.0f : 1.0f;
    float2 ndcXY = input.position.xy;
    ndcXY.y *= tiny3d_ProjectionParams.x;

    float4 world = mul(tiny3d_MatrixInvVP, float4(ndcXY, 0.5f, 1.0f));
    output.direction = world.xyz / world.w - tiny3d_CameraWorldPos.xyz;
    output.position  = float4(ndcXY, farZ, 1.0f);
    return output;
}
