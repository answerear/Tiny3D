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


#include "PostProcessShaderSources.h"
#include "../Common/SampleShaders.h"


namespace Tiny3D
{
    namespace
    {
        bool selectEffectPair(CommonSampleShader psShader,
                              const char *&vsCode, size_t &vsSize,
                              const char *&psCode, size_t &psSize)
        {
            vsCode = nullptr;
            vsSize = 0;
            psCode = nullptr;
            psSize = 0;

            SampleShaderSource vsSource;
            SampleShaderSource psSource;
            if (!selectCommonSampleShaderSource(CommonSampleShader::kPostProcessVS, vsSource)
                || !selectCommonSampleShaderSource(psShader, psSource))
            {
                return false;
            }

            vsCode = vsSource.data;
            vsSize = vsSource.size;
            psCode = psSource.data;
            psSize = psSource.size;
            return true;
        }
    }

    //--------------------------------------------------------------------------

    bool getGrayscaleEffectShader(const char *&vsCode, size_t &vsSize,
                                  const char *&psCode, size_t &psSize)
    {
        return selectEffectPair(CommonSampleShader::kGrayscalePS,
                                vsCode, vsSize, psCode, psSize);
    }

    //--------------------------------------------------------------------------

    bool getInvertEffectShader(const char *&vsCode, size_t &vsSize,
                               const char *&psCode, size_t &psSize)
    {
        return selectEffectPair(CommonSampleShader::kInvertPS,
                                vsCode, vsSize, psCode, psSize);
    }

    //--------------------------------------------------------------------------

    bool getTintEffectShader(const char *&vsCode, size_t &vsSize,
                             const char *&psCode, size_t &psSize)
    {
        return selectEffectPair(CommonSampleShader::kTintPS,
                                vsCode, vsSize, psCode, psSize);
    }
}
