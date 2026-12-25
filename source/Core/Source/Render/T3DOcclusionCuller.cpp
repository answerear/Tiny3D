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

#include "Render/T3DOcclusionCuller.h"

#include "Bound/T3DAabbBound.h"
#include "Bound/T3DBound.h"
#include "Bound/T3DCapsuleBound.h"
#include "Bound/T3DObbBound.h"
#include "Bound/T3DSphereBound.h"
#include "Component/T3DCamera.h"
#include "Component/T3DRenderable.h"
#include "Component/T3DTransform3D.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DGameObject.h"
#include "Material/T3DPass.h"
#include "Material/T3DShaderKeyword.h"
#include "Material/T3DShaderVariant.h"
#include "Material/T3DTechnique.h"
#include "RHI/T3DRHICapabilities.h"
#include "RHI/T3DRHIRenderer.h"
#include "Render/T3DBlendState.h"
#include "Render/T3DConstantBuffer.h"
#include "Render/T3DDepthStencilState.h"
#include "Render/T3DGPUProfiler.h"
#include "Render/T3DRasterizerState.h"
#include "Render/T3DRenderResourceManager.h"
#include "Render/T3DVertexBuffer.h"
#include "Render/T3DVertexDeclaration.h"
#include "Resource/T3DShader.h"
#include "Resource/T3DShaderManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>


namespace Tiny3D
{
    namespace
    {
        const Real kTeleportDistance = Real(25.0);
        /// cos(45 deg)
        const Real kTeleportCosAngle = Real(0.70710678);
        const Real kMinProxyHalfSize = Real(0.005);
        const Real kProxyExpand = Real(0.001);

        const char *kProxyVSHLSL = R"(
cbuffer Tiny3DPerDraw : register(b0)
{
    row_major float4x4 tiny3d_ObjectToWorld;
    row_major float4x4 tiny3d_WorldToObject;
};
cbuffer Tiny3DPerFrame : register(b1)
{
    row_major float4x4 tiny3d_MatrixVP;
};
float4 main(float3 position : POSITION) : SV_POSITION
{
    float4 worldPos = mul(tiny3d_ObjectToWorld, float4(position, 1.0f));
    return mul(tiny3d_MatrixVP, worldPos);
}
)";

        const char *kProxyPSHLSL = R"(
float4 main() : SV_TARGET
{
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
)";

        const char *kProxyVSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require
layout(std140) uniform type_Tiny3DPerDraw
{
    mat4 tiny3d_ObjectToWorld;
    mat4 tiny3d_WorldToObject;
} Tiny3DPerDraw;
layout(std140) uniform type_Tiny3DPerFrame
{
    mat4 tiny3d_MatrixVP;
} Tiny3DPerFrame;
layout(location = 0) in vec3 in_var_POSITION;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
}
)";

        const char *kProxyPSGL = R"(#version 400
#extension GL_ARB_separate_shader_objects : require
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    out_var_SV_Target = vec4(0.0, 0.0, 0.0, 0.0);
}
)";

        const char *kProxyVSGLES = R"(#version 300 es
precision highp float;
layout(std140) uniform type_Tiny3DPerDraw
{
    mat4 tiny3d_ObjectToWorld;
    mat4 tiny3d_WorldToObject;
} Tiny3DPerDraw;
layout(std140) uniform type_Tiny3DPerFrame
{
    mat4 tiny3d_MatrixVP;
} Tiny3DPerFrame;
layout(location = 0) in vec3 in_var_POSITION;
void main()
{
    vec4 worldPos = vec4(in_var_POSITION, 1.0) * Tiny3DPerDraw.tiny3d_ObjectToWorld;
    gl_Position = worldPos * Tiny3DPerFrame.tiny3d_MatrixVP;
}
)";

        const char *kProxyPSGLES = R"(#version 300 es
precision mediump float;
layout(location = 0) out vec4 out_var_SV_Target;
void main()
{
    out_var_SV_Target = vec4(0.0, 0.0, 0.0, 0.0);
}
)";

        ShaderVariantPtr compileBuiltinProxyShader(const char *nameSuffix, SHADER_STAGE stage,
            const char *hlsl, const char *gl, const char *gles, ShaderPtr &outDummyShader)
        {
            outDummyShader = nullptr;
            RHIRendererPtr renderer = (Agent::getInstancePtr() != nullptr) ? T3D_AGENT.getActiveRHIRenderer() : nullptr;
            if (renderer == nullptr)
            {
                return nullptr;
            }

            const String &rendererName = renderer->getName();
            const char *code = nullptr;
            if (rendererName == RHIRenderer::DIRECT3D11)
            {
                code = hlsl;
            }
            else if (rendererName == RHIRenderer::OPENGL4)
            {
                code = gl;
            }
            else if (rendererName == RHIRenderer::OPENGLES3)
            {
                code = gles;
            }
            if (code == nullptr)
            {
                return nullptr;
            }

            ShaderKeyword keyword;
            keyword.addKeyword("");
            keyword.generate();

            ShaderVariantPtr variant = ShaderVariant::create(std::move(keyword), code, strlen(code));
            if (variant == nullptr)
            {
                return nullptr;
            }
            variant->setShaderStage(stage);
            variant->setLanguage(renderer->getShadingLanguage());

            static uint32_t sCounter = 0;
            const String name = String("T3DOcclusionProxy_") + nameSuffix + "_" + std::to_string(++sCounter);
            ShaderPtr shader = T3D_SHADER_MGR.createShader("Hidden-" + name);
            TechniquePtr tech = Technique::create(name);
            PassPtr pass = Pass::create(name);
            if (shader == nullptr || tech == nullptr || pass == nullptr
                || !tech->addPass(pass) || !shader->addTechnique(tech))
            {
                return nullptr;
            }
            variant->setPass(pass);

            TResult ret = variant->compile();
            if (T3D_SUCCEEDED(ret))
            {
                ret = variant->reflect();
            }
            if (T3D_FAILED(ret))
            {
                T3D_LOG_ERROR(LOG_TAG_RENDER, "OcclusionCuller : failed to build proxy shader %s [%d]", name.c_str(), ret);
                return nullptr;
            }

            outDummyShader = shader;
            return variant;
        }
    }

    //--------------------------------------------------------------------------

    TResult OcclusionCuller::init()
    {
        mFrameIndex = 0;
        mQueryRingSize = kDefaultQueryRing;
        mStates.clear();
        mCameraStates.clear();
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::destroy()
    {
        mStates.clear();
        mCameraStates.clear();
        mPerDrawSlotMap.clear();
        mProxySlotMap.clear();

        mRingStaging.clear();
        mRingStaging.shrink_to_fit();
        mRingCB = nullptr;
        mRingFrameSlots = 0;
        mRingFrameBytes = 0;
        mRingCurrentBaseOffset = 0;
        mRingCBReady = false;
        mUseNoOverwriteCB = false;

        mProxyBlendState = nullptr;
        mCheckDepthState = nullptr;
        mCheckDepthStateReversedZ = nullptr;
        mProxyDepthState = nullptr;
        mProxyDepthStateReversedZ = nullptr;
        mProxyRasterizer = nullptr;
        mProxyFallbackPerDrawCB = nullptr;
        mProxyPerFrameCB = nullptr;
        mProxyCubeVB = nullptr;
        mProxyVertexDecl = nullptr;
        mProxyPS = nullptr;
        mProxyVS = nullptr;
        mProxyDummyPS = nullptr;
        mProxyDummyVS = nullptr;
        mProxyResourcesAttempted = false;
        mProxyResourcesReady = false;

        mCapabilityChecked = false;
        mSupported = false;
        mUnsupportedLogged = false;
        mCheckCountsSamples = false;
        mFrameIndex = 0;
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::beginFrame()
    {
        ++mFrameIndex;
        mPerDrawSlotMap.clear();
        mProxySlotMap.clear();
        mRingCBReady = false;
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::markFrustumVisible(Camera *camera, Renderable *renderable)
    {
        if (camera == nullptr || renderable == nullptr)
        {
            return;
        }

        const StateKey key {camera, renderable};
        auto itr = mStates.find(key);
        if (itr == mStates.end())
        {
            ObjectState state;
            state.queries.resize(mQueryRingSize);
            state.issuedFrame.assign(mQueryRingSize, 0);
            state.lastFrustumVisibleFrame = mFrameIndex;
            state.prevFrustumVisibleFrame = 0;
            state.visibilityFrame = 0;
            state.visibility = OcclusionVisibility::kUnknown;
            mStates.emplace(key, std::move(state));
        }
        else
        {
            ObjectState &state = itr->second;
            if (state.lastFrustumVisibleFrame != mFrameIndex)
            {
                state.prevFrustumVisibleFrame = state.lastFrustumVisibleFrame;
                state.lastFrustumVisibleFrame = mFrameIndex;
            }
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::pruneStaleStates()
    {
        const uint64_t expireThreshold = static_cast<uint64_t>(mQueryRingSize) * 2ull;
        for (auto itr = mStates.begin(); itr != mStates.end(); )
        {
            if (itr->second.lastFrustumVisibleFrame + expireThreshold < mFrameIndex)
            {
                itr = mStates.erase(itr);
            }
            else
            {
                ++itr;
            }
        }

        for (auto itr = mCameraStates.begin(); itr != mCameraStates.end(); )
        {
            if (itr->second.lastFrame + expireThreshold < mFrameIndex)
            {
                itr = mCameraStates.erase(itr);
            }
            else
            {
                ++itr;
            }
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::packPerDrawMatrices(float *dst, const Matrix4 &objToWorld, const Matrix4 &worldToObj)
    {
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                dst[r * 4 + c] = static_cast<float>(objToWorld[r][c]);
                dst[16 + r * 4 + c] = static_cast<float>(worldToObj[r][c]);
            }
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::packProxyMatrix(float *dst, const Vector3 &aabbMin, const Vector3 &aabbMax)
    {
        const Vector3 center = (aabbMin + aabbMax) * Real(0.5);
        Vector3 size = aabbMax - aabbMin;
        size[0] = std::max(size.x() + kProxyExpand * Real(2.0), kMinProxyHalfSize * Real(2.0));
        size[1] = std::max(size.y() + kProxyExpand * Real(2.0), kMinProxyHalfSize * Real(2.0));
        size[2] = std::max(size.z() + kProxyExpand * Real(2.0), kMinProxyHalfSize * Real(2.0));

        Matrix4 proxyModel(
            size.x(), Real(0.0), Real(0.0), center.x(),
            Real(0.0), size.y(), Real(0.0), center.y(),
            Real(0.0), Real(0.0), size.z(), center.z(),
            Real(0.0), Real(0.0), Real(0.0), Real(1.0));
        packPerDrawMatrices(dst, proxyModel, Matrix4::IDENTITY);
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::prepareRingConstantBuffer(
        RHIContext *ctx,
        const TArray<Renderable *> &uniqueRenderables,
        const TArray<Renderable *> &ocProxyCandidates)
    {
        mRingCBReady = false;
        if (ctx == nullptr)
        {
            return false;
        }

        const RHICapabilities &caps = ctx->getCapabilities();
        if (!caps.supportsConstantBufferOffset)
        {
            return false;
        }

        const uint32_t stride = std::max<uint32_t>(256u, caps.constantBufferOffsetAlignment);
        const bool useNoOverwrite = caps.supportsConstantBufferNoOverwrite;
        const uint32_t neededSlots = 1u + static_cast<uint32_t>(uniqueRenderables.size() + ocProxyCandidates.size());

        const bool needRecreate = (mRingCB == nullptr)
            || (stride != mRingStride)
            || (useNoOverwrite != mUseNoOverwriteCB)
            || (neededSlots > mRingFrameSlots);

        if (needRecreate)
        {
            uint32_t newCapacity = std::max<uint32_t>(256u, mRingFrameSlots);
            while (newCapacity < neededSlots)
            {
                newCapacity *= 2u;
            }

            mRingStride = stride;
            mUseNoOverwriteCB = useNoOverwrite;
            mRingFrameSlots = newCapacity;
            mRingFrameBytes = newCapacity * mRingStride;
            mRingStaging.assign(mRingFrameBytes, 0);

            const uint32_t ringFrames = mUseNoOverwriteCB ? kRingBufferFrames : 1u;
            Buffer initData;
            initData.Data = nullptr;
            initData.DataSize = static_cast<size_t>(mRingFrameBytes) * ringFrames;
            mRingCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
                "Tiny3DPerDraw", 0, initData, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
            if (mRingCB == nullptr)
            {
                mRingFrameSlots = 0;
                mRingFrameBytes = 0;
                return false;
            }
            mRingCB->setDebugName("Tiny3DPerDraw Ring CB");
        }

        const uint32_t ringSlot = mUseNoOverwriteCB ? static_cast<uint32_t>(mFrameIndex % kRingBufferFrames) : 0u;
        mRingCurrentBaseOffset = ringSlot * mRingFrameBytes;
        const bool discardWhole = (ringSlot == 0);

        uint32_t curSlot = 0;
        // slot 0: IDENTITY（供合批使用）
        packPerDrawMatrices(reinterpret_cast<float *>(mRingStaging.data()), Matrix4::IDENTITY, Matrix4::IDENTITY);
        ++curSlot;

        mPerDrawSlotMap.reserve(uniqueRenderables.size());
        for (Renderable *r : uniqueRenderables)
        {
            if (r == nullptr || r->getGameObject() == nullptr)
            {
                continue;
            }
            Transform3D *xform = static_cast<Transform3D *>(r->getGameObject()->getTransformNode());
            if (xform == nullptr)
            {
                continue;
            }
            const Matrix4 &worldMat = xform->getLocalToWorldTransform().getAffineMatrix();
            const Matrix4 worldToObj = worldMat.inverse();
            float *dst = reinterpret_cast<float *>(mRingStaging.data() + static_cast<size_t>(curSlot) * mRingStride);
            packPerDrawMatrices(dst, worldMat, worldToObj);
            mPerDrawSlotMap.emplace(r, curSlot);
            ++curSlot;
        }

        mProxySlotMap.reserve(ocProxyCandidates.size());
        for (Renderable *r : ocProxyCandidates)
        {
            Vector3 aabbMin, aabbMax;
            if (!resolveRenderableWorldAabb(r, aabbMin, aabbMax))
            {
                continue;
            }
            float *dst = reinterpret_cast<float *>(mRingStaging.data() + static_cast<size_t>(curSlot) * mRingStride);
            packProxyMatrix(dst, aabbMin, aabbMax);
            mProxySlotMap.emplace(r, curSlot);
            ++curSlot;
        }

        const uint32_t activeBytes = std::max<uint32_t>(curSlot, 1u) * mRingStride;
        Buffer slice;
        slice.Data = mRingStaging.data();
        slice.DataSize = activeBytes;
        const size_t written = mRingCB->writeData(mRingCurrentBaseOffset, slice, discardWhole);
        slice.Data = nullptr;
        if (written != activeBytes)
        {
            return false;
        }

        mRingCBReady = true;
        return true;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::getIdentityPerDrawRange(ConstantBufferRange &outRange) const
    {
        if (!mRingCBReady || mRingCB == nullptr)
        {
            return false;
        }
        outRange.offset = mRingCurrentBaseOffset;
        outRange.size = mRingStride;
        return true;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::getPerDrawRange(Renderable *renderable, ConstantBufferRange &outRange) const
    {
        if (!mRingCBReady || mRingCB == nullptr || renderable == nullptr)
        {
            return false;
        }
        const auto itr = mPerDrawSlotMap.find(renderable);
        if (itr == mPerDrawSlotMap.end())
        {
            return false;
        }
        outRange.offset = mRingCurrentBaseOffset + itr->second * mRingStride;
        outRange.size = mRingStride;
        return true;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::getProxyPerDrawRange(Renderable *renderable, ConstantBufferRange &outRange) const
    {
        if (!mRingCBReady || mRingCB == nullptr || renderable == nullptr)
        {
            return false;
        }
        const auto itr = mProxySlotMap.find(renderable);
        if (itr == mProxySlotMap.end())
        {
            return false;
        }
        outRange.offset = mRingCurrentBaseOffset + itr->second * mRingStride;
        outRange.size = mRingStride;
        return true;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::isSupported(RHIContext *ctx)
    {
        if (ctx == nullptr)
        {
            return false;
        }

        if (!mCapabilityChecked)
        {
            const RHICapabilities &caps = ctx->getCapabilities();
            mSupported = caps.supportsBinaryOcclusionQuery && caps.supportsPredication;
            mCheckCountsSamples = caps.supportsOcclusionQuery;
            mCapabilityChecked = true;

            if (!mSupported && !mUnsupportedLogged)
            {
                mUnsupportedLogged = true;
                T3D_LOG_WARNING(LOG_TAG_RENDER,
                    "OcclusionCuller : hardware binary occlusion query (%d) or predication (%d) is unavailable, fallback to regular drawing.",
                    caps.supportsBinaryOcclusionQuery ? 1 : 0,
                    caps.supportsPredication ? 1 : 0);
            }
        }

        return mSupported;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::ensureProxyResources(RHIContext *ctx)
    {
        if (mProxyResourcesReady)
        {
            return true;
        }
        if (mProxyResourcesAttempted || ctx == nullptr)
        {
            return false;
        }
        mProxyResourcesAttempted = true;

        mProxyVS = compileBuiltinProxyShader("VS", SHADER_STAGE::kVertex,
            kProxyVSHLSL, kProxyVSGL, kProxyVSGLES, mProxyDummyVS);
        mProxyPS = compileBuiltinProxyShader("PS", SHADER_STAGE::kPixel,
            kProxyPSHLSL, kProxyPSGL, kProxyPSGLES, mProxyDummyPS);
        if (mProxyVS == nullptr || mProxyPS == nullptr)
        {
            T3D_LOG_WARNING(LOG_TAG_RENDER, "OcclusionCuller : proxy shaders unavailable on current backend, OC disabled.");
            return false;
        }

        VertexAttributes attribs;
        attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        mProxyVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mProxyVS.get());

        // 单位立方体 [-0.5, +0.5]^3 的 36 个顶点
        static const Vector3 kBoxVerts[kProxyBoxVertexCount] =
        {
            // -Z
            {-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f},
            {-0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f},
            // +Z
            { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f},
            { 0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f},
            // -X
            {-0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f},
            {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f,  0.5f},
            // +X
            { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f},
            { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f},
            // +Y
            {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f},
            {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f},
            // -Y
            {-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f},
            {-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f},
        };

        Buffer vbData;
        vbData.Data = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(kBoxVerts));
        vbData.DataSize = sizeof(kBoxVerts);
        mProxyCubeVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(Vector3), kProxyBoxVertexCount, vbData, MemoryType::kBoth, Usage::kImmutable, kCPUNone);
        vbData.Data = nullptr;
        if (mProxyCubeVB != nullptr)
        {
            mProxyCubeVB->setDebugName("Occlusion Proxy Unit Cube VB");
        }

        Buffer cbFrame;
        cbFrame.DataSize = 64;
        cbFrame.Data = T3D_POD_NEW_ARRAY(uint8_t, cbFrame.DataSize);
        memset(cbFrame.Data, 0, cbFrame.DataSize);
        mProxyPerFrameCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
            "Tiny3DPerFrame", 1, cbFrame, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
        cbFrame.Data = nullptr;

        Buffer cbPerDraw;
        cbPerDraw.DataSize = 128;
        cbPerDraw.Data = T3D_POD_NEW_ARRAY(uint8_t, cbPerDraw.DataSize);
        memset(cbPerDraw.Data, 0, cbPerDraw.DataSize);
        mProxyFallbackPerDrawCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
            "Tiny3DPerDraw", 0, cbPerDraw, MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
        cbPerDraw.Data = nullptr;

        RasterizerDesc rasterDesc;
        rasterDesc.CullMode = CullingMode::kNone;
        mProxyRasterizer = T3D_RENDER_STATE_MGR.loadRasterizerState(rasterDesc);

        DepthStencilDesc proxyDepthDesc;
        proxyDepthDesc.DepthTestEnable = true;
        proxyDepthDesc.DepthWriteEnable = false;
        proxyDepthDesc.DepthFunc = CompareFunction::kLessEqual;
        mProxyDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(proxyDepthDesc);

        DepthStencilDesc proxyDepthReversedDesc = proxyDepthDesc;
        proxyDepthReversedDesc.DepthFunc = CompareFunction::kGreaterEqual;
        mProxyDepthStateReversedZ = T3D_RENDER_STATE_MGR.loadDepthStencilState(proxyDepthReversedDesc);

        DepthStencilDesc checkDepthDesc;
        checkDepthDesc.DepthTestEnable = true;
        checkDepthDesc.DepthWriteEnable = false;
        checkDepthDesc.DepthFunc = CompareFunction::kLess;
        mCheckDepthState = T3D_RENDER_STATE_MGR.loadDepthStencilState(checkDepthDesc);

        DepthStencilDesc checkDepthReversedDesc = checkDepthDesc;
        checkDepthReversedDesc.DepthFunc = CompareFunction::kGreater;
        mCheckDepthStateReversedZ = T3D_RENDER_STATE_MGR.loadDepthStencilState(checkDepthReversedDesc);

        BlendDesc proxyBlendDesc;
        for (uint32_t i = 0; i < BlendDesc::kMaxRenderTarget; ++i)
        {
            proxyBlendDesc.RenderTargetStates[i].ColorMask = kWriteMaskNone;
        }
        mProxyBlendState = T3D_RENDER_STATE_MGR.loadBlendState(proxyBlendDesc);

        mProxyResourcesReady = (mProxyVertexDecl != nullptr && mProxyCubeVB != nullptr
            && mProxyPerFrameCB != nullptr && mProxyFallbackPerDrawCB != nullptr
            && mProxyRasterizer != nullptr && mProxyDepthState != nullptr && mProxyDepthStateReversedZ != nullptr
            && mCheckDepthState != nullptr && mCheckDepthStateReversedZ != nullptr && mProxyBlendState != nullptr);

        return mProxyResourcesReady;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::beginCamera(RHIContext *ctx, Camera *camera, bool validationEnabled)
    {
        if (ctx == nullptr || camera == nullptr || !camera->isOcclusionCullingEnabled())
        {
            return false;
        }

        if (!isSupported(ctx) || !ensureProxyResources(ctx))
        {
            return false;
        }

        // 上传当前相机的 Tiny3DPerFrame（VP 矩阵）
        const Matrix4 &matVP = ctx->getProjViewMatrix();
        float vpData[16];
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                vpData[r * 4 + c] = static_cast<float>(matVP[r][c]);
            }
        }
        Buffer vpBuf;
        vpBuf.Data = reinterpret_cast<uint8_t *>(vpData);
        vpBuf.DataSize = sizeof(vpData);
        mProxyPerFrameCB->writeData(0, vpBuf, true);
        vpBuf.Data = nullptr;

        CameraState &camState = mCameraStates[camera];
        bool teleported = false;
        Vector3 curPos = Vector3::ZERO;
        Vector3 curForward = Vector3::UNIT_Z;
        if (camera->getGameObject() != nullptr && camera->getGameObject()->getTransformNode() != nullptr)
        {
            Transform3D *camXform = static_cast<Transform3D *>(camera->getGameObject()->getTransformNode());
            const Matrix4 &camMat = camXform->getLocalToWorldTransform().getAffineMatrix();
            curPos = camXform->getLocalToWorldTransform().getTranslation();
            curForward = Vector3(camMat[0][2], camMat[1][2], camMat[2][2]);
            if (curForward.length2() > REAL_EPSILON)
            {
                curForward.normalize();
            }
            else
            {
                curForward = Vector3::UNIT_Z;
            }
        }

        if (camState.lastFrame == 0 || camState.lastFrame + 1 != mFrameIndex)
        {
            teleported = true;
        }
        else if ((curPos - camState.lastWorldPos).length() > kTeleportDistance
            || curForward.dot(camState.lastForward) < kTeleportCosAngle)
        {
            teleported = true;
        }

        camState.lastWorldPos = curPos;
        camState.lastForward = curForward;
        camState.lastFrame = mFrameIndex;
        camState.teleported = teleported;

        // 校验：按即将复用的 slot 收取最老一轮的 checkQuery 统计
        const uint32_t reuseSlot = static_cast<uint32_t>(mFrameIndex % mQueryRingSize);
        uint32_t checkIssuedCount = 0;
        uint32_t checkReadyCount = 0;
        uint32_t checkErrors = 0;

        for (auto &pair : mStates)
        {
            if (pair.first.camera != camera)
            {
                continue;
            }

            ObjectState &state = pair.second;
            if (teleported)
            {
                state.visibility = OcclusionVisibility::kUnknown;
                state.visibilityFrame = 0;
            }

            // 1) 在被复用前统计该槽位的旧查询是否可见/Pending
            if (reuseSlot < state.issuedFrame.size() && state.issuedFrame[reuseSlot] != 0
                && state.queries[reuseSlot] != nullptr)
            {
                ++camState.stats.testedQueries;
                QueryResult reuseRes;
                const QueryStatus reuseStatus = ctx->resolveQuery(state.queries[reuseSlot].get(), reuseRes);
                if (reuseStatus == QueryStatus::kReady)
                {
                    if (reuseRes.samplesPassed > 0)
                    {
                        ++camState.stats.visibleQueries;
                    }
                    if (!teleported && state.issuedFrame[reuseSlot] > state.visibilityFrame)
                    {
                        state.visibility = (reuseRes.samplesPassed > 0)
                            ? OcclusionVisibility::kVisible : OcclusionVisibility::kOccluded;
                        state.visibilityFrame = state.issuedFrame[reuseSlot];
                    }
                }
                else if (reuseStatus == QueryStatus::kPending)
                {
                    ++camState.stats.pendingQueries;
                }
                state.issuedFrame[reuseSlot] = 0;
            }

            // 2) 非阻塞收取尚未采纳的最近已就绪遮挡结果（从新到旧尝试）
            if (!teleported)
            {
                uint32_t bestOrder[8];
                uint32_t orderCount = 0;
                const uint32_t count = std::min<uint32_t>(mQueryRingSize, 8u);
                for (uint32_t s = 0; s < count; ++s)
                {
                    if (state.issuedFrame[s] > state.visibilityFrame && state.queries[s] != nullptr)
                    {
                        bestOrder[orderCount++] = s;
                    }
                }
                if (orderCount > 1)
                {
                    std::sort(bestOrder, bestOrder + orderCount,
                        [&state](uint32_t a, uint32_t b)
                        {
                            return state.issuedFrame[a] > state.issuedFrame[b];
                        });
                }
                for (uint32_t idx = 0; idx < orderCount; ++idx)
                {
                    const uint32_t s = bestOrder[idx];
                    QueryResult res;
                    if (ctx->resolveQuery(state.queries[s].get(), res) == QueryStatus::kReady)
                    {
                        state.visibility = (res.samplesPassed > 0)
                            ? OcclusionVisibility::kVisible : OcclusionVisibility::kOccluded;
                        state.visibilityFrame = state.issuedFrame[s];
                        break;
                    }
                }
            }

            // 3) 收取同一 slot 上 4 帧前的校验 Query
            if (reuseSlot < state.checkIssuedFrame.size() && state.checkIssuedFrame[reuseSlot] != 0)
            {
                const RHIQueryPtr &cq = state.checkQueries[reuseSlot];
                state.checkIssuedFrame[reuseSlot] = 0;
                if (validationEnabled && cq != nullptr)
                {
                    ++checkIssuedCount;
                    QueryResult checkRes;
                    if (ctx->resolveQuery(cq.get(), checkRes) == QueryStatus::kReady)
                    {
                        ++checkReadyCount;
                        if (checkRes.samplesPassed > 0)
                        {
                            camState.stats.validationWorstSamples =
                                std::max(camState.stats.validationWorstSamples, checkRes.samplesPassed);
                            if (mCheckCountsSamples && checkRes.samplesPassed <= kCheckSampleTolerance)
                            {
                                ++camState.stats.validationMinorHits;
                            }
                            else
                            {
                                ++checkErrors;
                            }
                        }
                    }
                }
            }
        }

        if (validationEnabled && checkIssuedCount > 0 && checkReadyCount == checkIssuedCount)
        {
            ++camState.stats.validationFrames;
            ++camState.stats.validationTotalFrames;
            if (checkErrors > 0)
            {
                ++camState.stats.validationBadFrames;
                ++camState.stats.validationTotalBadFrames;
                camState.stats.validationErrorSum += checkErrors;
                camState.stats.validationErrorMax = std::max(camState.stats.validationErrorMax, checkErrors);
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    Real OcclusionCuller::computeNearSafeThresholdSq(Camera *camera) const
    {
        if (camera == nullptr)
        {
            return Real(0.25);
        }

        const Real zNear = std::max(camera->getNearPlaneDistance(), Real(0.01));
        const Real aspect = std::max(camera->getAspectRatio(), Real(0.1));
        Real dCorner = zNear;

        if (camera->getProjectionType() == Camera::Projection::kPerspective)
        {
            const Real halfFov = camera->getFovY().valueRadians() * Real(0.5);
            const Real tanHalfFov = std::tan(halfFov);
            dCorner = zNear * std::sqrt(Real(1.0) + tanHalfFov * tanHalfFov * (Real(1.0) + aspect * aspect));
        }
        else
        {
            const Real halfH = std::max(camera->getOrthographicSize(), Real(0.0));
            const Real halfW = halfH * aspect;
            dCorner = std::sqrt(zNear * zNear + halfW * halfW + halfH * halfH);
        }

        const Real safeDist = std::max(Real(0.5), Real(2.0) * dCorner);
        return safeDist * safeDist;
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::resolveRenderableWorldAabb(Renderable *renderable, Vector3 &outMin, Vector3 &outMax)
    {
        if (renderable == nullptr)
        {
            return false;
        }

        GameObject *go = renderable->getGameObject();
        Bound *bound = renderable->getRenderBound();
        if (bound == nullptr && go != nullptr)
        {
            const auto bounds = go->getComponents<Bound>();
            for (const auto &candidate : bounds)
            {
                if (candidate != nullptr && candidate->isEnabled())
                {
                    bound = candidate.get();
                    break;
                }
            }
        }
        else if (bound != nullptr && !bound->isEnabled())
        {
            bound = nullptr;
        }

        if (bound == nullptr)
        {
            return false;
        }

        switch (bound->getType())
        {
        case Bound::Type::AABB:
            {
                const Aabb &aabb = static_cast<const AabbBound *>(bound)->getAabb();
                outMin = Vector3(aabb.getMinX(), aabb.getMinY(), aabb.getMinZ());
                outMax = Vector3(aabb.getMaxX(), aabb.getMaxY(), aabb.getMaxZ());
            }
            break;
        case Bound::Type::SPHERE:
            {
                const Sphere &s = static_cast<const SphereBound *>(bound)->getSphere();
                const Vector3 r(s.getRadius(), s.getRadius(), s.getRadius());
                outMin = s.getCenter() - r;
                outMax = s.getCenter() + r;
            }
            break;
        case Bound::Type::OBB:
            {
                const Obb &obb = static_cast<const ObbBound *>(bound)->getObb();
                const Vector3 &ax0 = obb.getAxis(0);
                const Vector3 &ax1 = obb.getAxis(1);
                const Vector3 &ax2 = obb.getAxis(2);
                const Real e0 = obb.getExtent(0);
                const Real e1 = obb.getExtent(1);
                const Real e2 = obb.getExtent(2);
                const Vector3 halfExtents(
                    std::fabs(ax0.x()) * e0 + std::fabs(ax1.x()) * e1 + std::fabs(ax2.x()) * e2,
                    std::fabs(ax0.y()) * e0 + std::fabs(ax1.y()) * e1 + std::fabs(ax2.y()) * e2,
                    std::fabs(ax0.z()) * e0 + std::fabs(ax1.z()) * e1 + std::fabs(ax2.z()) * e2);
                outMin = obb.getCenter() - halfExtents;
                outMax = obb.getCenter() + halfExtents;
            }
            break;
        case Bound::Type::CAPSULE:
            {
                const Capsule &cap = static_cast<const CapsuleBound *>(bound)->getCapsule();
                const Vector3 &p0 = cap.getPoint0();
                const Vector3 &p1 = cap.getPoint1();
                const Vector3 r(cap.getRadius(), cap.getRadius(), cap.getRadius());
                outMin = Vector3(std::min(p0.x(), p1.x()), std::min(p0.y(), p1.y()), std::min(p0.z(), p1.z())) - r;
                outMax = Vector3(std::max(p0.x(), p1.x()), std::max(p0.y(), p1.y()), std::max(p0.z(), p1.z())) + r;
            }
            break;
        default:
            return false;
        }

        return (outMax.x() >= outMin.x() && outMax.y() >= outMin.y() && outMax.z() >= outMin.z());
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::classifyRenderable(
        Camera *camera,
        Renderable *renderable,
        const Vector3 &cameraPos,
        Real nearSafeSq,
        OcclusionClass &outClass,
        Real &outDistSq,
        Vector3 &outMin,
        Vector3 &outMax) const
    {
        outClass = OcclusionClass::kDirectDraw;
        outDistSq = Real(0.0);

        if (camera == nullptr || renderable == nullptr || !renderable->isOcclusionCullable())
        {
            return false;
        }

        if (!resolveRenderableWorldAabb(renderable, outMin, outMax))
        {
            return false;
        }

        // 保守略扩，防止极薄/退化盒漏光栅化
        const Vector3 nearest(
            std::max(outMin.x() - kProxyExpand, std::min(cameraPos.x(), outMax.x() + kProxyExpand)),
            std::max(outMin.y() - kProxyExpand, std::min(cameraPos.y(), outMax.y() + kProxyExpand)),
            std::max(outMin.z() - kProxyExpand, std::min(cameraPos.z(), outMax.z() + kProxyExpand)));
        outDistSq = nearest.distance2(cameraPos);

        if (outDistSq <= nearSafeSq)
        {
            outClass = OcclusionClass::kNearPlane;
            return true;
        }

        const auto camItr = mCameraStates.find(camera);
        if (camItr != mCameraStates.end() && camItr->second.teleported)
        {
            outClass = OcclusionClass::kUnknownDraw;
            return true;
        }

        const auto itr = mStates.find(StateKey {camera, renderable});
        if (itr == mStates.end())
        {
            outClass = OcclusionClass::kUnknownDraw;
            return true;
        }

        const ObjectState &state = itr->second;
        if (state.prevFrustumVisibleFrame + 1 != mFrameIndex)
        {
            outClass = OcclusionClass::kUnknownDraw;
            return true;
        }

        if (state.visibility == OcclusionVisibility::kUnknown
            || state.visibilityFrame == 0
            || state.visibilityFrame + kMaxHistoryAge < mFrameIndex)
        {
            outClass = OcclusionClass::kUnknownDraw;
            return true;
        }

        if (state.visibility == OcclusionVisibility::kOccluded)
        {
            outClass = OcclusionClass::kPrevOccluded;
        }
        else if (state.visibility == OcclusionVisibility::kVisible)
        {
            outClass = OcclusionClass::kPrevVisibleDraw;
        }
        else
        {
            outClass = OcclusionClass::kUnknownDraw;
        }

        return true;
    }

    //--------------------------------------------------------------------------

    uint32_t OcclusionCuller::computeDepthBucket(Real distSq, Real minDistSq, Real maxDistSq, uint32_t bucketCount)
    {
        if (bucketCount <= 1u || maxDistSq <= minDistSq)
        {
            return 0u;
        }

        const Real d = std::sqrt(std::max(distSq, Real(0.0)));
        const Real dMin = std::sqrt(std::max(minDistSq, Real(0.0)));
        const Real dMax = std::sqrt(std::max(maxDistSq, Real(0.0)));
        if (dMax <= dMin)
        {
            return 0u;
        }

        const Real t = std::max(Real(0.0), std::min((d - dMin) / (dMax - dMin), Real(0.999999)));
        return std::min<uint32_t>(bucketCount - 1u, static_cast<uint32_t>(t * static_cast<Real>(bucketCount)));
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::issueProxyQueries(
        RHIContext *ctx,
        Camera *camera,
        TArray<OcclusionBucketItem> &items,
        GPUProfiler *profiler)
    {
        if (ctx == nullptr || camera == nullptr || items.empty() || !mProxyResourcesReady)
        {
            return;
        }

        T3D_RHI_DEBUG_GROUP(ctx, "OC Proxy Queries");
        if (profiler != nullptr)
        {
            profiler->beginScope(ctx, "OC Proxy Queries");
        }

        ctx->setPredication(nullptr);
        ctx->setVertexShader(mProxyVS.get());
        ctx->setPixelShader(mProxyPS.get());
        ctx->setRasterizerState(mProxyRasterizer.get());
        ctx->setDepthStencilState(camera->isReversedZActive()
            ? mProxyDepthStateReversedZ.get() : mProxyDepthState.get());
        ctx->setBlendState(mProxyBlendState.get());
        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
        ctx->setVertexDeclaration(mProxyVertexDecl.get());
        ctx->setVertexBuffer(0, mProxyCubeVB.get(), sizeof(Vector3), 0);

        const uint32_t curSlot = static_cast<uint32_t>(mFrameIndex % mQueryRingSize);
        const bool useRing = isRingConstantBufferReady();

        // Tiny3DPerFrame 在整个代理 Pass 中不变，仅需绑定槽位 1 一次
        ctx->setVSConstantBuffer(1, mProxyPerFrameCB.get());

        auto submitProxyForItem = [&](OcclusionBucketItem &item)
        {
            item.query = nullptr;
            if (!item.hasValidBounds || item.renderable == nullptr)
            {
                return;
            }

            auto itr = mStates.find(StateKey {camera, item.renderable});
            if (itr == mStates.end())
            {
                return;
            }
            ObjectState &state = itr->second;
            if (curSlot >= state.queries.size())
            {
                return;
            }
            if (state.queries[curSlot] == nullptr)
            {
                state.queries[curSlot] = ctx->createQuery(QueryType::kBinaryOcclusion);
            }
            RHIQuery *query = state.queries[curSlot].get();
            if (query == nullptr)
            {
                return;
            }

            ConstantBufferRange proxyRange;
            if (useRing && getProxyPerDrawRange(item.renderable, proxyRange))
            {
                ctx->setVSConstantBuffer(0, mRingCB.get(), proxyRange);
            }
            else
            {
                alignas(16) float perDraw[32];
                packProxyMatrix(perDraw, item.aabbMin, item.aabbMax);
                Buffer buf;
                buf.Data = reinterpret_cast<uint8_t *>(perDraw);
                buf.DataSize = sizeof(perDraw);
                mProxyFallbackPerDrawCB->writeData(0, buf, true);
                buf.Data = nullptr;

                ctx->setVSConstantBuffer(0, mProxyFallbackPerDrawCB.get());
            }

            if (T3D_SUCCEEDED(ctx->beginQuery(query)))
            {
                ctx->render(kProxyBoxVertexCount, 0);
                if (T3D_SUCCEEDED(ctx->endQuery(query)))
                {
                    state.issuedFrame[curSlot] = mFrameIndex;
                    item.query = query;
                }
            }
        };

        // 先为 H 类（上帧被遮挡，紧接着 Pass 3 要用到其结果做 predication）发代理查询
        for (OcclusionBucketItem &item : items)
        {
            if (item.ocClass == OcclusionClass::kPrevOccluded)
            {
                submitProxyForItem(item);
            }
        }

        // 再为 U / V 类发代理查询，把最远距离反馈到后续帧历史
        for (OcclusionBucketItem &item : items)
        {
            if (item.ocClass == OcclusionClass::kUnknownDraw
                || item.ocClass == OcclusionClass::kPrevVisibleDraw)
            {
                submitProxyForItem(item);
            }
        }

        ctx->setPredication(nullptr);

        if (profiler != nullptr)
        {
            profiler->endScope(ctx);
        }
    }

    //--------------------------------------------------------------------------

    bool OcclusionCuller::beginValidationChecks(RHIContext *ctx)
    {
        if (ctx == nullptr || !mProxyResourcesReady)
        {
            return false;
        }

        ctx->setPredication(nullptr);
        ctx->setDepthStencilState(ctx->isReversedZActive()
            ? mCheckDepthStateReversedZ.get() : mCheckDepthState.get());
        ctx->setBlendState(mProxyBlendState.get());
        return true;
    }

    //--------------------------------------------------------------------------

    RHIQuery *OcclusionCuller::beginObjectValidationQuery(RHIContext *ctx, Camera *camera, Renderable *renderable)
    {
        if (ctx == nullptr || camera == nullptr || renderable == nullptr)
        {
            return nullptr;
        }

        auto itr = mStates.find(StateKey {camera, renderable});
        if (itr == mStates.end())
        {
            return nullptr;
        }

        ObjectState &state = itr->second;
        const uint32_t curSlot = static_cast<uint32_t>(mFrameIndex % mQueryRingSize);
        if (state.checkQueries.size() != mQueryRingSize)
        {
            state.checkQueries.resize(mQueryRingSize);
            state.checkIssuedFrame.assign(mQueryRingSize, 0);
        }

        if (state.checkQueries[curSlot] == nullptr)
        {
            const QueryType checkType = mCheckCountsSamples ? QueryType::kOcclusion : QueryType::kBinaryOcclusion;
            state.checkQueries[curSlot] = ctx->createQuery(checkType);
        }

        RHIQuery *query = state.checkQueries[curSlot].get();
        if (query == nullptr || T3D_FAILED(ctx->beginQuery(query)))
        {
            return nullptr;
        }
        return query;
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::endObjectValidationQuery(RHIContext *ctx, Camera *camera, Renderable *renderable, RHIQuery *query)
    {
        if (ctx == nullptr || camera == nullptr || renderable == nullptr || query == nullptr)
        {
            return;
        }

        if (T3D_SUCCEEDED(ctx->endQuery(query)))
        {
            auto itr = mStates.find(StateKey {camera, renderable});
            if (itr != mStates.end())
            {
                const uint32_t curSlot = static_cast<uint32_t>(mFrameIndex % mQueryRingSize);
                if (curSlot < itr->second.checkIssuedFrame.size())
                {
                    itr->second.checkIssuedFrame[curSlot] = mFrameIndex;
                }
            }
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::endValidationChecks(RHIContext *ctx)
    {
        if (ctx != nullptr)
        {
            ctx->setPredication(nullptr);
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::recordCameraFrameStats(Camera *camera, uint32_t totalOCObjects, uint32_t hClassObjects)
    {
        if (camera == nullptr)
        {
            return;
        }
        CameraState &camState = mCameraStates[camera];
        camState.stats.totalOCObjects += totalOCObjects;
        camState.stats.hClassObjects += hClassObjects;
    }

    //--------------------------------------------------------------------------

    const OcclusionStats *OcclusionCuller::getStats(Camera *camera) const
    {
        const auto itr = mCameraStates.find(camera);
        if (itr == mCameraStates.end())
        {
            return nullptr;
        }
        return &itr->second.stats;
    }

    //--------------------------------------------------------------------------

    void OcclusionCuller::resetPeriodicStats(Camera *camera)
    {
        auto itr = mCameraStates.find(camera);
        if (itr == mCameraStates.end())
        {
            return;
        }
        OcclusionStats &s = itr->second.stats;
        const uint64_t totalFrames = s.validationTotalFrames;
        const uint64_t totalBad = s.validationTotalBadFrames;
        s = OcclusionStats {};
        s.validationTotalFrames = totalFrames;
        s.validationTotalBadFrames = totalBad;
    }
}
