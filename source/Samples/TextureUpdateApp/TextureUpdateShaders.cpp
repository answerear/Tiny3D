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

#include "TextureUpdateShaders.h"

#include "../Common/SampleShaderSource.h"

#if defined(T3D_OS_WINDOWS)
#include "Generated/TextureUpdateShaders_hlsl.h"
#include "Generated/TextureUpdateShaders_gl4.h"
#elif defined(T3D_OS_LINUX)
#include "Generated/TextureUpdateShaders_gl4.h"
#elif defined(T3D_OS_OSX)
#include "Generated/TextureUpdateShaders_msl_osx.h"
#elif defined(T3D_OS_IOS)
#include "Generated/TextureUpdateShaders_msl_ios.h"
#endif

#define LOG_TAG_APP     "APP"

namespace Tiny3D
{
    namespace
    {
        const char *getShaderName(TextureUpdateShaderKind kind, bool doubleSided)
        {
            switch (kind)
            {
            case TextureUpdateShaderKind::kSolidLit:
                return doubleSided ? "TexUpdate-SolidLit-2S" : "TexUpdate-SolidLit";
            case TextureUpdateShaderKind::kTex2DSample:
                return doubleSided ? "TexUpdate-Tex2D-2S" : "TexUpdate-Tex2D";
            case TextureUpdateShaderKind::kTex2DArray:
                return doubleSided ? "TexUpdate-Tex2DArray-2S" : "TexUpdate-Tex2DArray";
            case TextureUpdateShaderKind::kTex3DSlice:
                return doubleSided ? "TexUpdate-Tex3DSlice-2S" : "TexUpdate-Tex3DSlice";
            case TextureUpdateShaderKind::kTexCubeReflect:
                return doubleSided ? "TexUpdate-TexCubeReflect-2S" : "TexUpdate-TexCubeReflect";
            default:
                return "TexUpdate-Unknown";
            }
        }

        SampleShaderSourceSet makeCommonVSSourceSet()
        {
            SampleShaderSourceSet set {};
            set.sampleName = "TextureUpdateApp";
            set.shaderId   = "texture_update_common_vs";
            set.stage      = SHADER_STAGE::kVertex;
#if defined(T3D_OS_WINDOWS)
            set.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_COMMON_VS);
            set.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_COMMON_VS_GL);
#elif defined(T3D_OS_LINUX)
            set.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_COMMON_VS_GL);
#elif defined(T3D_OS_OSX)
            set.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_COMMON_VS_MSL_OSX);
#elif defined(T3D_OS_IOS)
            set.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_COMMON_VS_MSL_IOS);
#endif
            return set;
        }

        bool makePSSourceSet(TextureUpdateShaderKind kind, SampleShaderSourceSet &outSet)
        {
            outSet = SampleShaderSourceSet {};
            outSet.sampleName = "TextureUpdateApp";
            outSet.stage      = SHADER_STAGE::kPixel;

            switch (kind)
            {
            case TextureUpdateShaderKind::kSolidLit:
                outSet.shaderId = "texture_update_solid_lit_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_SOLID_LIT_PS);
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_SOLID_LIT_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_SOLID_LIT_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_SOLID_LIT_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_SOLID_LIT_PS_MSL_IOS);
#endif
                return true;

            case TextureUpdateShaderKind::kTex2DSample:
                outSet.shaderId = "texture_update_tex2d_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_PS);
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_PS_MSL_IOS);
#endif
                return true;

            case TextureUpdateShaderKind::kTex2DArray:
                outSet.shaderId = "texture_update_tex2d_array_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_ARRAY_PS);
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_ARRAY_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_ARRAY_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_ARRAY_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX2D_ARRAY_PS_MSL_IOS);
#endif
                return true;

            case TextureUpdateShaderKind::kTex3DSlice:
                outSet.shaderId = "texture_update_tex3d_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX3D_PS);
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX3D_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX3D_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX3D_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEX3D_PS_MSL_IOS);
#endif
                return true;

            case TextureUpdateShaderKind::kTexCubeReflect:
                outSet.shaderId = "texture_update_texcube_ps";
#if defined(T3D_OS_WINDOWS)
                outSet.hlsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEXCUBE_PS);
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEXCUBE_PS_GL);
#elif defined(T3D_OS_LINUX)
                outSet.glsl = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEXCUBE_PS_GL);
#elif defined(T3D_OS_OSX)
                outSet.mslMacOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEXCUBE_PS_MSL_OSX);
#elif defined(T3D_OS_IOS)
                outSet.mslIOS = makeTextShaderBlob(TextureUpdateGenerated::TEXTURE_UPDATE_TEXCUBE_PS_MSL_IOS);
#endif
                return true;

            default:
                return false;
            }
        }
    }

    //--------------------------------------------------------------------------

    ShaderPtr createTextureUpdateShader(TextureUpdateShaderKind kind, bool doubleSided)
    {
        RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
        if (renderer == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : no active renderer, skip shader creation !");
            return nullptr;
        }

        SampleShaderSourceSet psSet {};
        if (!makePSSourceSet(kind, psSet))
        {
            return nullptr;
        }

        ShaderVariantPtr vs = createSampleShaderVariant(makeCommonVSSourceSet());
        ShaderVariantPtr ps = createSampleShaderVariant(psSet);
        if (vs == nullptr || ps == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "TextureUpdateApp : shader [%s] unavailable on [%s], degrading gracefully !",
                getShaderName(kind, doubleSided), renderer->getName().c_str());
            return nullptr;
        }

        RenderStatePtr renderState = RenderState::create();
        renderState->setBlendDesc(BlendDesc());
        renderState->setDepthStencilDesc(DepthStencilDesc());

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = doubleSided ? CullingMode::kNone : CullingMode::kBack;
        renderState->setRasterizerDesc(rasterDesc);

        const char *shaderName = getShaderName(kind, doubleSided);
        PassPtr pass = Pass::create("ForwardBase");
        pass->addTag(ShaderLab::kBuiltinTagLightMode, ShaderLab::kBuiltinLightModeForwardBaseStr);
        if (T3D_FAILED(pass->addShaderVariant(vs->getShaderKeyword(), vs)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : failed to add VS for [%s] !", shaderName);
            return nullptr;
        }
        if (T3D_FAILED(pass->addShaderVariant(ps->getShaderKeyword(), ps)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : failed to add PS for [%s] !", shaderName);
            return nullptr;
        }
        pass->setRenderState(renderState);

        TechniquePtr tech = Technique::create(String(shaderName) + "-Tech");
        tech->addPass(pass);
        tech->addTag(ShaderLab::kBuiltinTagQueue, ShaderLab::kBuiltinQueueGeometryStr);

        ShaderPtr shader = T3D_SHADER_MGR.createShader(shaderName);
        if (shader == nullptr)
        {
            return nullptr;
        }
        shader->addTechnique(tech);
        return shader;
    }
}
