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

#ifndef __COMPUTE_LEGACY_TEST_SHADERS_H__
#define __COMPUTE_LEGACY_TEST_SHADERS_H__

// =============================================================================
// Registered Backend-Specific Test Fixture (P5.1 ComputeApp)
// =============================================================================
// Case:     K25 two samplers one texture (CaseTwoSamplersOneTexture)
// Backend:  OpenGL 4 (GLSL)
// Reason:   Intentionally feeds legacy HLSLCross `SPIRV_Cross_Combined<Tex><Sampler>`
//           uniform names without HLSL register numbers to exercise the legacy
//           compatibility branch of GL4ContextBase::parseCombinedSamplerName()
//           and sequential sampler slot assignment. Current `scc` emits
//           `T3D_Combined_t#s#l<len>...` (covered by K26/K27/K28) and therefore
//           cannot reproduce the legacy prefix from source.
// Expected: Stripe 0 [point, linear] -> (R≈0, G≈64); Stripe 1 [linear, point] -> (R≈64, G≈0).
// =============================================================================

namespace Tiny3D
{
namespace ComputeLegacyTestFixtures
{

static const char K25_TWO_SAMPLERS_LEGACY_COMBINED_PS_GL[] =
    "#version 430\n"
    "uniform sampler2D SPIRV_Cross_CombinedsrcTexsamplersrcTex;\n"
    "uniform sampler2D SPIRV_Cross_CombinedsrcTexsamplerSecond;\n"
    "out vec4 fragColor;\n"
    "void main()\n"
    "{\n"
    "    float a = textureLod(SPIRV_Cross_CombinedsrcTexsamplersrcTex, vec2(0.375, 0.5), 0.0).r;\n"
    "    float b = textureLod(SPIRV_Cross_CombinedsrcTexsamplerSecond, vec2(0.375, 0.5), 0.0).r;\n"
    "    fragColor = vec4(a, b, 0.0, 1.0);\n"
    "}\n";

} // namespace ComputeLegacyTestFixtures
} // namespace Tiny3D

#endif  /*__COMPUTE_LEGACY_TEST_SHADERS_H__*/
