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


#include "HDRShaderSources.h"
#include "../Common/SampleShaders.h"


namespace Tiny3D
{
    namespace
    {
        CommonSampleShader mapHDRShader(HDRShader id)
        {
            switch (id)
            {
            case HDRShader::kForwardVS:         return CommonSampleShader::kForwardVS;
            case HDRShader::kForwardPS:         return CommonSampleShader::kForwardPS;
            case HDRShader::kShadowVS:          return CommonSampleShader::kShadowVS;
            case HDRShader::kEmissiveVS:        return CommonSampleShader::kHdrEmissiveVS;
            case HDRShader::kEmissivePS:        return CommonSampleShader::kHdrEmissivePS;
            case HDRShader::kPostVS:            return CommonSampleShader::kPostProcessVS;
            case HDRShader::kBloomPrefilterPS:  return CommonSampleShader::kHdrBloomPrefilterPS;
            case HDRShader::kBloomDownsamplePS: return CommonSampleShader::kHdrBloomDownsamplePS;
            case HDRShader::kBloomUpsamplePS:   return CommonSampleShader::kHdrBloomUpsamplePS;
            case HDRShader::kTonemapPS:         return CommonSampleShader::kHdrTonemapPS;
            default:                            return CommonSampleShader::kCount;
            }
        }
    }

    //--------------------------------------------------------------------------

    bool getHDRShaderCode(HDRShader id, const char *&code, size_t &size)
    {
        code = nullptr;
        size = 0;

        SampleShaderSource source;
        if (!selectCommonSampleShaderSource(mapHDRShader(id), source))
        {
            return false;
        }

        code = source.data;
        size = source.size;
        return true;
    }

    //--------------------------------------------------------------------------

    ShaderVariantPtr createHDRShaderVariant(HDRShader id, SHADER_STAGE stage)
    {
        SampleShaderSource source;
        if (!selectCommonSampleShaderSource(mapHDRShader(id), source))
        {
            return nullptr;
        }
        if (stage != SHADER_STAGE::kUnknown && source.stage != stage)
        {
            return nullptr;
        }
        return createSampleShaderVariant(source);
    }
}
