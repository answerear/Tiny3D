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

#pragma once

// Metal Shading Language (MSL) Shaders

const char *SAMPLE_VERTEX_SHADER_MSL =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "\n"
    "struct Tiny3DPerDraw\n"
    "{\n"
    "    float4x4 tiny3d_ObjectToWorld;\n"
    "    float4x4 tiny3d_WorldToObject;\n"
    "};\n"
    "\n"
    "struct Tiny3DPerFrame\n"
    "{\n"
    "    float4x4 tiny3d_MatrixV;\n"
    "    float4x4 tiny3d_MatrixP;\n"
    "    float4x4 tiny3d_MatrixVP;\n"
    "};\n"
    "\n"
    "struct VSIn\n"
    "{\n"
    "    float3 position [[attribute(0)]];\n"
    "    float2 uv       [[attribute(1)]];\n"
    "};\n"
    "\n"
    "struct VSOut\n"
    "{\n"
    "    float4 position [[position]];\n"
    "    float2 uv;\n"
    "};\n"
    "\n"
    "vertex VSOut main0(\n"
    "    VSIn in [[stage_in]],\n"
    "    constant Tiny3DPerDraw &perDraw [[buffer(0)]],\n"
    "    constant Tiny3DPerFrame &perFrame [[buffer(1)]])\n"
    "{\n"
    "    VSOut out;\n"
    "    float4x4 mvp = perDraw.tiny3d_ObjectToWorld * perFrame.tiny3d_MatrixVP;\n"
    "    out.position = float4(in.position, 1.0) * mvp;\n"
    "    out.uv = in.uv;\n"
    "    return out;\n"
    "}\n";

const char *SAMPLE_PIXEL_SHADER_MSL =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "\n"
    "struct PSIn\n"
    "{\n"
    "    float4 position [[position]];\n"
    "    float2 uv;\n"
    "};\n"
    "\n"
    "fragment float4 main0(\n"
    "    PSIn in [[stage_in]],\n"
    "    texture2d<float> texCube [[texture(0)]],\n"
    "    sampler samplertexCube [[sampler(0)]])\n"
    "{\n"
    "    return texCube.sample(samplertexCube, in.uv);\n"
    "}\n";
