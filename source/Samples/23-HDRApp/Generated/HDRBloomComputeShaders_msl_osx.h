/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

// =============================================================================
// Hand-written macOS MSL for HDRApp bloom compute kernels.
// Resource names match HDRBloomTonemapBehaviour material bindings.
// =============================================================================

#pragma once

namespace Tiny3D
{
namespace HDRBloomComputeGenerated
{

#define T3D_HDR_BLOOM_DOWNSAMPLE_MSL_OSX \
    "#include <metal_stdlib>\n" \
    "using namespace metal;\n" \
    "// tiny3d_thread_group_size 8 8 1\n" \
    "kernel void main0(\n" \
    "    texture2d<float, access::write> _Output [[texture(0)]],\n" \
    "    texture2d<float> _MainTex [[texture(1)]],\n" \
    "    uint2 gid [[thread_position_in_grid]])\n" \
    "{\n" \
    "    if (gid.x >= _Output.get_width() || gid.y >= _Output.get_height())\n" \
    "        return;\n" \
    "    uint2 p = gid * 2u;\n" \
    "    float3 color = (_MainTex.read(p).rgb\n" \
    "        + _MainTex.read(p + uint2(1u, 0u)).rgb\n" \
    "        + _MainTex.read(p + uint2(0u, 1u)).rgb\n" \
    "        + _MainTex.read(p + uint2(1u, 1u)).rgb) * 0.25f;\n" \
    "    _Output.write(float4(color, 1.0f), gid);\n" \
    "}\n"

#define T3D_HDR_BLOOM_UPSAMPLE_MSL_OSX \
    "#include <metal_stdlib>\n" \
    "using namespace metal;\n" \
    "// tiny3d_thread_group_size 8 8 1\n" \
    "static float3 bilinear(texture2d<float> tex, float2 coord, int2 size)\n" \
    "{\n" \
    "    float2 t = coord - 0.5f;\n" \
    "    int2 i0 = int2(floor(t));\n" \
    "    float2 f = t - float2(i0);\n" \
    "    int2 i1 = min(i0 + 1, size - 1);\n" \
    "    i0 = clamp(i0, int2(0), size - 1);\n" \
    "    float3 a = tex.read(uint2(i0)).rgb;\n" \
    "    float3 b = tex.read(uint2(i1.x, i0.y)).rgb;\n" \
    "    float3 c = tex.read(uint2(i0.x, i1.y)).rgb;\n" \
    "    float3 d = tex.read(uint2(i1)).rgb;\n" \
    "    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);\n" \
    "}\n" \
    "kernel void main0(\n" \
    "    texture2d<float, access::write> _Output [[texture(0)]],\n" \
    "    texture2d<float> _MainTex [[texture(1)]],\n" \
    "    texture2d<float> _BloomTex [[texture(2)]],\n" \
    "    uint2 gid [[thread_position_in_grid]])\n" \
    "{\n" \
    "    uint w = _Output.get_width();\n" \
    "    uint h = _Output.get_height();\n" \
    "    if (gid.x >= w || gid.y >= h)\n" \
    "        return;\n" \
    "    int2 bsize = int2(_BloomTex.get_width(), _BloomTex.get_height());\n" \
    "    float2 bscale = float2(bsize);\n" \
    "    float3 color = _MainTex.read(gid).rgb;\n" \
    "    float2 d = 1.0f / float2(w, h);\n" \
    "    float2 uv = (float2(gid) + 0.5f) * d;\n" \
    "    float3 bloom = bilinear(_BloomTex, (uv + float2(-d.x, -d.y)) * bscale, bsize)\n" \
    "        + bilinear(_BloomTex, (uv + float2(d.x, -d.y)) * bscale, bsize)\n" \
    "        + bilinear(_BloomTex, (uv + float2(-d.x, d.y)) * bscale, bsize)\n" \
    "        + bilinear(_BloomTex, (uv + float2(d.x, d.y)) * bscale, bsize);\n" \
    "    _Output.write(float4(color + bloom * 0.25f, 1.0f), gid);\n" \
    "}\n"

static const char HDR_BLOOM_DOWNSAMPLE_CS_RGBA16F_MSL_OSX[] = T3D_HDR_BLOOM_DOWNSAMPLE_MSL_OSX;
static const char HDR_BLOOM_DOWNSAMPLE_CS_RGBA32F_MSL_OSX[] = T3D_HDR_BLOOM_DOWNSAMPLE_MSL_OSX;
static const char HDR_BLOOM_DOWNSAMPLE_CS_R11G11B10F_MSL_OSX[] = T3D_HDR_BLOOM_DOWNSAMPLE_MSL_OSX;
static const char HDR_BLOOM_DOWNSAMPLE_CS_RGBA8_MSL_OSX[] = T3D_HDR_BLOOM_DOWNSAMPLE_MSL_OSX;

static const char HDR_BLOOM_UPSAMPLE_CS_RGBA16F_MSL_OSX[] = T3D_HDR_BLOOM_UPSAMPLE_MSL_OSX;
static const char HDR_BLOOM_UPSAMPLE_CS_RGBA32F_MSL_OSX[] = T3D_HDR_BLOOM_UPSAMPLE_MSL_OSX;
static const char HDR_BLOOM_UPSAMPLE_CS_R11G11B10F_MSL_OSX[] = T3D_HDR_BLOOM_UPSAMPLE_MSL_OSX;
static const char HDR_BLOOM_UPSAMPLE_CS_RGBA8_MSL_OSX[] = T3D_HDR_BLOOM_UPSAMPLE_MSL_OSX;

} // namespace HDRBloomComputeGenerated
} // namespace Tiny3D
