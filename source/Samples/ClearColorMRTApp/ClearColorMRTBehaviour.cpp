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


#include "ClearColorMRTBehaviour.h"
#include "ClearColorMRTShaders.h"
#include "Input/T3DInput.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DTime.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHICapabilities.h"
#include "RHI/T3DRHIRenderer.h"
#include "Render/T3DRenderBufferDesc.h"

#include <algorithm>
#include <cmath>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        Buffer wrapBytes(void *data, size_t bytes)
        {
            Buffer buf;
            buf.Data = static_cast<uint8_t *>(data);
            buf.DataSize = bytes;
            return buf;
        }

        Buffer allocBytes(size_t bytes)
        {
            Buffer buf;
            buf.DataSize = bytes;
            buf.Data = T3D_POD_NEW_ARRAY(uint8_t, bytes);
            memset(buf.Data, 0, bytes);
            return buf;
        }

        const ColorRGBA kClearColor(0.02f, 0.02f, 0.025f, 0.0f);
        const Vector3 kAmbient(0.12f, 0.1f, 0.09f);

        const Vector3 kLampColor(1.8f, 1.3f, 0.75f);
        const Real kLampRange = 5.5f;
        const Vector3 kCaseLightColor(1.4f, 1.45f, 1.6f);
        const Real kCaseLightRange = 4.5f;

        const SampleBarScene::TourWaypoint kPath[] =
        {
            { { -6.5f, 1.7f, -4.5f }, { -1.0f, 1.6f, 3.0f } },
            { { -2.5f, 1.6f, -2.5f }, { 0.0f, 1.9f, 4.5f } },
            { { 0.5f, 1.5f, -1.0f }, { 0.0f, 2.1f, 4.5f } },
            { { 3.0f, 1.6f, -2.0f }, { 6.3f, 1.4f, 0.0f } },
            { { 4.6f, 1.5f, -1.4f }, { 6.3f, 1.4f, 0.0f } },
            { { 5.2f, 1.45f, -1.05f }, { 6.3f, 1.3f, 0.0f } },
            { { 4.0f, 1.7f, -3.5f }, { 4.0f, 1.4f, 2.0f } },
            { { -1.0f, 1.8f, -4.5f }, { -2.0f, 1.6f, 3.0f } },
        };
        const uint32_t kPathCount = sizeof(kPath) / sizeof(kPath[0]);
        const Real kSegmentTime = 4.5f;

        const char *bottleClearModeName(ClearColorMRTBehaviour::BottleClearMode mode)
        {
            switch (mode)
            {
            case ClearColorMRTBehaviour::BottleClearMode::kNormalMRT:
                return "1: Normal G-16 MRT Clear [RT0=(0,0,0,0) alpha=0, RT1=(1,1,1,1)]";
            case ClearColorMRTBehaviour::BottleClearMode::kBugAlphaOne:
                return "2: Bug Compare - Alpha Hardcoded to 1 [RT0=(0,0,0,1) -> bottles turn dark]";
            case ClearColorMRTBehaviour::BottleClearMode::kBugUniformZero:
                return "3: Bug Compare - Uniform Clear(0) [RT1 reveal=0 -> background turns black]";
            case ClearColorMRTBehaviour::BottleClearMode::kClearRectWindow:
                return "4: Live G-16 clearColorRect [clears projected bottle rect inside purple tint]";
            default:
                return "Unknown";
            }
        }
    }

    //--------------------------------------------------------------------------

    ClearColorMRTBehaviour::ClearColorMRTBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    ClearColorMRTBehaviour::~ClearColorMRTBehaviour()
    {
        teardown();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::setBottleClearMode(BottleClearMode mode)
    {
        if (mode == BottleClearMode::kClearRectWindow && mInitialized && !mSupportsClearRect)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ClearColorMRT : supportsClearColorRect is false on this backend, keeping mode %s.",
                bottleClearModeName(mBottleClearMode));
            return;
        }
        mBottleClearMode = mode;
        T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : G-16 bottle WBOIT mode -> %s", bottleClearModeName(mBottleClearMode));
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onAwake()
    {
        mCamera = getGameObject()->getComponent<Camera>();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onUpdate()
    {
        if (Input::getInstancePtr() != nullptr)
        {
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_1) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_1))
            {
                setBottleClearMode(BottleClearMode::kNormalMRT);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_2) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_2))
            {
                setBottleClearMode(BottleClearMode::kBugAlphaOne);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_3) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_3))
            {
                setBottleClearMode(BottleClearMode::kBugUniformZero);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_4) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_4))
            {
                setBottleClearMode(BottleClearMode::kClearRectWindow);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_G))
            {
                const uint32_t next = (static_cast<uint32_t>(mBottleClearMode) + 1u)
                    % static_cast<uint32_t>(BottleClearMode::kCount);
                setBottleClearMode(static_cast<BottleClearMode>(next));
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_P))
            {
                mPaused = !mPaused;
                T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : camera tour %s", mPaused ? "PAUSED" : "RESUMED");
            }
        }

        if (!mPaused)
        {
            const Real dt = std::min(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
            mElapsed += dt;
        }

        SampleBarScene::evaluateTour(kPath, kPathCount, kSegmentTime, mElapsed, mEye, mLookAt);
        if (mCamera != nullptr)
        {
            mCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onDestroy()
    {
        teardown();
    }

    //--------------------------------------------------------------------------

    bool ClearColorMRTBehaviour::setup(RHIContext *ctx)
    {
        const RHICapabilities &caps = ctx->getCapabilities();
        const String &rendererName = T3D_AGENT.getActiveRHIRenderer()->getName();
        mGLFamily = (rendererName == RHIRenderer::OPENGL4);
        mDualSource = caps.supportsDualSourceBlend;

        ShaderPtr dummy;
        mSceneVS = createClearColorMRTShader(ClearColorMRTShader::kSceneVS, dummy);
        mDummyShaders.push_back(dummy);
        mScenePS = createClearColorMRTShader(ClearColorMRTShader::kScenePS, dummy);
        mDummyShaders.push_back(dummy);
        mWindowPS = createClearColorMRTShader(mDualSource ? ClearColorMRTShader::kWindowPS : ClearColorMRTShader::kWindowFallbackPS, dummy);
        mDummyShaders.push_back(dummy);
        mCaseGlassPS = createClearColorMRTShader(ClearColorMRTShader::kCaseGlassPS, dummy);
        mDummyShaders.push_back(dummy);
        mFullscreenVS = createClearColorMRTShader(ClearColorMRTShader::kFullscreenVS, dummy);
        mDummyShaders.push_back(dummy);
        if (mSceneVS == nullptr || mScenePS == nullptr || mWindowPS == nullptr || mCaseGlassPS == nullptr || mFullscreenVS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : shaders unavailable on %s, only Direct3D11 and OpenGL 4 are supported.",
                rendererName.c_str());
            return false;
        }

        RenderTarget *dst = mCamera->getSrcRenderTarget();
        if (dst == nullptr)
        {
            dst = mCamera->getRenderTarget();
        }
        uint32_t width = 0;
        uint32_t height = 0;
        PixelFormat colorFormat = PixelFormat::E_PF_R8G8B8A8;
        if (dst != nullptr && dst->getType() == RenderTarget::Type::E_RT_TEXTURE && dst->getRenderTexture() != nullptr)
        {
            width = dst->getRenderTexture()->getWidth();
            height = dst->getRenderTexture()->getHeight();
            colorFormat = dst->getRenderTexture()->getPixelFormat();
        }
        else
        {
            const auto &desc = T3D_AGENT.getDefaultRenderWindow()->getDescriptor();
            width = desc.Width;
            height = desc.Height;
        }

        mTargetWidth = width;
        mTargetHeight = height;
        mSupportsClearRect = caps.supportsClearColorRect;
        if (mBottleClearMode == BottleClearMode::kClearRectWindow && !mSupportsClearRect)
        {
            mBottleClearMode = BottleClearMode::kNormalMRT;
        }

        mColorTex = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTColor", width, height, colorFormat, 1, 1, 0, true);
        mDepthTex = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTDepth", width, height, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
        if (mColorTex == nullptr || mDepthTex == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : failed to create %ux%u color/depth render textures.", width, height);
            return false;
        }
        mTarget = RenderTarget::create(mColorTex, mDepthTex);
        if (mTarget == nullptr)
        {
            return false;
        }

        VertexAttributes attribs;
        attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attribs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        attribs.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
        mSceneDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mSceneVS.get());
        mFullscreenDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mFullscreenVS.get());

        TArray<SceneVertex> opaque;
        TArray<SceneVertex> bottles;
        TArray<SceneVertex> window;
        TArray<SceneVertex> caseGlass;
        mBottleBounds.clear();
        SampleBarScene::buildBarScene<SceneVertex>(opaque, bottles, window, caseGlass, &mBottleBounds);
        mOpaqueVertexCount = static_cast<uint32_t>(opaque.size());
        mBottleVertexCount = static_cast<uint32_t>(bottles.size());
        mWindowVertexCount = static_cast<uint32_t>(window.size());
        mCaseGlassVertexCount = static_cast<uint32_t>(caseGlass.size());
        mOpaqueVB = createVB(opaque);
        mBottleVB = createVB(bottles);
        mWindowVB = createVB(window);
        mCaseGlassVB = createVB(caseGlass);

        const TArray<SceneVertex> fullscreen =
        {
            { { -1.0f, -1.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
            { { -1.0f, 3.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
            { { 3.0f, -1.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
        };
        mFullscreenVB = createVB(fullscreen);

        Buffer cb = allocBytes(sizeof(float) * 60);
        mSceneCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(kClearMRTSceneParamsName, 0, cb, MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
        cb.release();

        RasterizerDesc raster;
        raster.CullMode = CullingMode::kNone;
        mRasterizer = T3D_RENDER_STATE_MGR.loadRasterizerState(raster);

        DepthStencilDesc opaqueDepth;
        mOpaqueDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(opaqueDepth);
        DepthStencilDesc glassDepth;
        glassDepth.DepthWriteEnable = false;
        mGlassDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(glassDepth);
        DepthStencilDesc noDepth;
        noDepth.DepthTestEnable = false;
        noDepth.DepthWriteEnable = false;
        mNoDepth = T3D_RENDER_STATE_MGR.loadDepthStencilState(noDepth);

        BlendDesc opaqueBlend;
        mOpaqueBlend = T3D_RENDER_STATE_MGR.loadBlendState(opaqueBlend);

        BlendDesc windowBlend;
        BlendDesc::RTBlendDesc &win = windowBlend.RenderTargetStates[0];
        win.BlendEnable = true;
        if (mDualSource)
        {
            win.SrcBlend = BlendFactor::kOne;
            win.DestBlend = BlendFactor::kSrc1Color;
        }
        else
        {
            win.SrcBlend = BlendFactor::kZero;
            win.DestBlend = BlendFactor::kSrcColor;
        }
        win.SrcBlendAlpha = BlendFactor::kZero;
        win.DstBlendAlpha = BlendFactor::kOne;
        mWindowBlend = T3D_RENDER_STATE_MGR.loadBlendState(windowBlend);

        BlendDesc caseBlend;
        BlendDesc::RTBlendDesc &glass = caseBlend.RenderTargetStates[0];
        glass.BlendEnable = true;
        glass.SrcBlend = BlendFactor::kBlendConstant;
        glass.DestBlend = BlendFactor::kOneMinusBlendConstant;
        glass.SrcBlendAlpha = BlendFactor::kZero;
        glass.DstBlendAlpha = BlendFactor::kOne;
        mCaseGlassBlend = T3D_RENDER_STATE_MGR.loadBlendState(caseBlend);

        const bool ok = (mSceneDecl != nullptr && mFullscreenDecl != nullptr
            && mOpaqueVB != nullptr && mBottleVB != nullptr && mWindowVB != nullptr && mCaseGlassVB != nullptr && mFullscreenVB != nullptr
            && mSceneCB != nullptr && mRasterizer != nullptr && mOpaqueDepth != nullptr && mGlassDepth != nullptr && mNoDepth != nullptr
            && mOpaqueBlend != nullptr && mWindowBlend != nullptr && mCaseGlassBlend != nullptr);
        if (!ok)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : failed to create buffers or render states.");
        }
        return ok && setupWboit(ctx, width, height);
    }

    //--------------------------------------------------------------------------

    bool ClearColorMRTBehaviour::setupWboit(RHIContext *ctx, uint32_t width, uint32_t height)
    {
        (void)ctx;

        ShaderPtr dummy;
        mWboitAccumPS = createClearColorMRTShader(ClearColorMRTShader::kWboitAccumPS, dummy);
        mDummyShaders.push_back(dummy);
        mWboitResolvePS = createClearColorMRTShader(ClearColorMRTShader::kWboitResolvePS, dummy);
        mDummyShaders.push_back(dummy);

        mWboitAccum = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTWboitAccum", width, height,
            PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, true);
        mWboitReveal = T3D_TEXTURE_MGR.createRenderTexture("ClearMRTWboitReveal", width, height,
            PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
        if (mWboitAccum != nullptr && mWboitReveal != nullptr)
        {
            RenderTextures wboitColors;
            wboitColors.push_back(mWboitAccum);
            wboitColors.push_back(mWboitReveal);
            mWboitTarget = RenderTarget::create(wboitColors, mDepthTex);
        }

        BlendDesc accumDesc;
        accumDesc.IndependentBlendEnable = true;
        BlendDesc::RTBlendDesc &rt0 = accumDesc.RenderTargetStates[0];
        rt0.BlendEnable = true;
        rt0.SrcBlend = BlendFactor::kOne;
        rt0.DestBlend = BlendFactor::kOne;
        rt0.SrcBlendAlpha = BlendFactor::kOne;
        rt0.DstBlendAlpha = BlendFactor::kOne;
        BlendDesc::RTBlendDesc &rt1 = accumDesc.RenderTargetStates[1];
        rt1.BlendEnable = true;
        rt1.SrcBlend = BlendFactor::kZero;
        rt1.DestBlend = BlendFactor::kOneMinusSrcColor;
        rt1.SrcBlendAlpha = BlendFactor::kZero;
        rt1.DstBlendAlpha = BlendFactor::kOneMinusSrcAlpha;
        mWboitAccumBlend = T3D_RENDER_STATE_MGR.loadBlendState(accumDesc);

        BlendDesc resolveDesc;
        BlendDesc::RTBlendDesc &res = resolveDesc.RenderTargetStates[0];
        res.BlendEnable = true;
        res.SrcBlend = BlendFactor::kSrcAlpha;
        res.DestBlend = BlendFactor::kOneMinusSrcAlpha;
        res.SrcBlendAlpha = BlendFactor::kZero;
        res.DstBlendAlpha = BlendFactor::kOne;
        mWboitResolveBlend = T3D_RENDER_STATE_MGR.loadBlendState(resolveDesc);

        mWboit = (mWboitAccumPS != nullptr && mWboitResolvePS != nullptr
            && mWboitAccum != nullptr && mWboitReveal != nullptr && mWboitTarget != nullptr
            && mWboitAccumBlend != nullptr && mWboitResolveBlend != nullptr);
        if (mWboit)
        {
            T3D_LOG_INFO(LOG_TAG_APP,
                "ClearColorMRT : %zu colored bottles use 2-RT WBOIT (RT0=RGBA16F accum, RT1=RGBA8 reveal, shared depth). "
                "Keys: [1] Normal G-16 MRT clear, [2] Bug: alpha=1, [3] Bug: uniform clear(0), [4] Live clearColorRect, [G] Cycle, [P] Pause.",
                mBottleBounds.size());
            T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : active G-16 bottle WBOIT mode -> %s",
                bottleClearModeName(mBottleClearMode));
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ClearColorMRT : failed to initialize 2-RT WBOIT resources for bottles.");
        }
        return true;
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::teardown()
    {
        mReady = false;
        mWboit = false;
        mWboitTarget = nullptr;
        if (mWboitAccum != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mWboitAccum);
            mWboitAccum = nullptr;
        }
        if (mWboitReveal != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mWboitReveal);
            mWboitReveal = nullptr;
        }
        mWboitResolveBlend = nullptr;
        mWboitAccumBlend = nullptr;
        mWboitResolvePS = nullptr;
        mWboitAccumPS = nullptr;
        mBottleVB = nullptr;
        mBottleBounds.clear();

        mTarget = nullptr;
        if (mColorTex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mColorTex);
            mColorTex = nullptr;
        }
        if (mDepthTex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mDepthTex);
            mDepthTex = nullptr;
        }
        mCaseGlassBlend = nullptr;
        mWindowBlend = nullptr;
        mOpaqueBlend = nullptr;
        mNoDepth = nullptr;
        mGlassDepth = nullptr;
        mOpaqueDepth = nullptr;
        mRasterizer = nullptr;
        mSceneCB = nullptr;
        mFullscreenVB = nullptr;
        mCaseGlassVB = nullptr;
        mWindowVB = nullptr;
        mOpaqueVB = nullptr;
        mFullscreenDecl = nullptr;
        mSceneDecl = nullptr;
        mFullscreenVS = nullptr;
        mCaseGlassPS = nullptr;
        mWindowPS = nullptr;
        mScenePS = nullptr;
        mSceneVS = nullptr;
        mDummyShaders.clear();
    }

    //--------------------------------------------------------------------------

    template <typename V>
    VertexBufferPtr ClearColorMRTBehaviour::createVB(const TArray<V> &vertices) const
    {
        Buffer data = wrapBytes(const_cast<V *>(vertices.data()), sizeof(V) * vertices.size());
        VertexBufferPtr vb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(V), static_cast<uint32_t>(vertices.size()),
            data, MemoryType::kBoth, Usage::kImmutable, kCPUNone);
        data.Data = nullptr;
        return vb;
    }

    //--------------------------------------------------------------------------

    Real ClearColorMRTBehaviour::caseGlassOpacity() const
    {
        return SampleBarScene::computeCaseGlassOpacity(mEye);
    }

    //--------------------------------------------------------------------------

    ClearRect ClearColorMRTBehaviour::computeBottlesScreenRect(const Matrix4 &viewProj) const
    {
        if (mTargetWidth == 0 || mTargetHeight == 0 || mBottleBounds.empty())
        {
            return ClearRect{ 0, 0, 0, 0 };
        }

        const float w = static_cast<float>(mTargetWidth);
        const float h = static_cast<float>(mTargetHeight);
        float minX = w;
        float minY = h;
        float maxX = 0.0f;
        float maxY = 0.0f;
        bool anyVisible = false;

        for (const BottleBounds &b : mBottleBounds)
        {
            float bMinX = w;
            float bMinY = h;
            float bMaxX = 0.0f;
            float bMaxY = 0.0f;
            bool bottleFront = false;

            for (int c = 0; c < 8; ++c)
            {
                const Real px = (c & 1) ? b.maxPt.x() : b.minPt.x();
                const Real py = (c & 2) ? b.maxPt.y() : b.minPt.y();
                const Real pz = (c & 4) ? b.maxPt.z() : b.minPt.z();
                const Vector4 clip = viewProj * Vector4(px, py, pz, 1.0f);
                if (clip.w() <= 0.1f)
                {
                    continue;
                }
                const float ndcX = static_cast<float>(clip.x() / clip.w());
                const float ndcY = static_cast<float>(clip.y() / clip.w());
                const float sx = (ndcX * 0.5f + 0.5f) * w;
                const float sy = (0.5f - ndcY * 0.5f) * h;
                bMinX = std::min(bMinX, sx);
                bMinY = std::min(bMinY, sy);
                bMaxX = std::max(bMaxX, sx);
                bMaxY = std::max(bMaxY, sy);
                bottleFront = true;
            }

            if (!bottleFront || bMaxX <= 0.0f || bMinX >= w || bMaxY <= 0.0f || bMinY >= h)
            {
                continue;
            }

            minX = std::min(minX, bMinX);
            minY = std::min(minY, bMinY);
            maxX = std::max(maxX, bMaxX);
            maxY = std::max(maxY, bMaxY);
            anyVisible = true;
        }

        if (!anyVisible)
        {
            return ClearRect{ 0, 0, 0, 0 };
        }

        constexpr float kPad = 14.0f;
        const int32_t x0 = std::max(0, static_cast<int32_t>(std::floor(minX - kPad)));
        const int32_t y0 = std::max(0, static_cast<int32_t>(std::floor(minY - kPad)));
        const int32_t x1 = std::min(static_cast<int32_t>(mTargetWidth), static_cast<int32_t>(std::ceil(maxX + kPad)));
        const int32_t y1 = std::min(static_cast<int32_t>(mTargetHeight), static_cast<int32_t>(std::ceil(maxY + kPad)));
        if (x1 <= x0 || y1 <= y0)
        {
            return ClearRect{ 0, 0, 0, 0 };
        }
        return ClearRect{ x0, y0, static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) };
    }

    //--------------------------------------------------------------------------

    TResult ClearColorMRTBehaviour::uploadCb(ConstantBuffer *cb, const void *data, size_t bytes)
    {
        Buffer buf = wrapBytes(const_cast<void *>(data), bytes);
        const size_t written = cb->writeData(0, buf, true);
        buf.Data = nullptr;
        return (written == bytes) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::packMatrix(float *dst, const Matrix4 &m) const
    {
        const Matrix4 packed = mGLFamily ? m.transpose() : m;
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                dst[r * 4 + c] = packed[r][c];
            }
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::drawVB(RHIContext *ctx, const VertexBufferPtr &vb, uint32_t stride, uint32_t vertexCount)
    {
        VertexBuffers vbs;
        vbs.push_back(vb);
        VertexStrides strides;
        strides.push_back(stride);
        VertexOffsets offsets;
        offsets.push_back(0);
        ctx->setVertexBuffers(0, vbs, strides, offsets);
        ctx->render(vertexCount, 0);
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::render(RHIContext *ctx)
    {
        ctx->setRenderTarget(mTarget.get());
        ctx->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        ctx->setViewProjectionTransform(mCamera->getViewMatrix(), mCamera->getProjectionMatrix());
        const Matrix4 logicalViewProj = mCamera->getProjectionMatrix() * mCamera->getViewMatrix();

        alignas(16) float data[60];
        packMatrix(data, ctx->getProjViewMatrix());
        float *lightPos = data + 16;
        float *lightColor = data + 16 + kClearMRTLightCount * 4;
        for (uint32_t i = 0; i < kClearMRTLightCount; ++i)
        {
            const bool lamp = (i < 3);
            const Vector3 &p = lamp ? SampleBarScene::kLampPos[i] : SampleBarScene::kCaseLightPos;
            const Vector3 &c = lamp ? kLampColor : kCaseLightColor;
            const float pos[4] = { p.x(), p.y(), p.z(), lamp ? kLampRange : kCaseLightRange };
            const float color[4] = { c.x(), c.y(), c.z(), 0.0f };
            memcpy(lightPos + i * 4, pos, sizeof(pos));
            memcpy(lightColor + i * 4, color, sizeof(color));
        }
        const float tail[3][4] =
        {
            { kAmbient.x(), kAmbient.y(), kAmbient.z(), 0.0f },
            { mEye.x(), mEye.y(), mEye.z(), 0.0f },
            { 0.35f, 0.18f, 0.9f, 0.0f },
        };
        memcpy(data + 48, tail, sizeof(tail));
        uploadCb(mSceneCB.get(), data, sizeof(data));

        ctx->clearColor(0, kClearColor);
        ctx->clearDepthStencil(1.0f, 0);
        ctx->beginPass();

        ctx->setRasterizerState(mRasterizer.get());
        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
        ConstantBuffers cbs;
        cbs.push_back(mSceneCB);
        ctx->setVSConstantBuffers(0, cbs);
        ctx->setPSConstantBuffers(0, cbs);
        ctx->setVertexShader(mSceneVS.get());
        ctx->setVertexDeclaration(mSceneDecl.get());

        ctx->setDepthStencilState(mOpaqueDepth.get());
        ctx->setBlendState(mOpaqueBlend.get());
        ctx->setPixelShader(mScenePS.get());
        drawVB(ctx, mOpaqueVB, sizeof(SceneVertex), mOpaqueVertexCount);

        if (mWboit && mBottleVertexCount > 0)
        {
            ctx->endPass();
            ctx->reset();

            renderBottlesWboit(ctx, logicalViewProj, cbs);

            ctx->setRenderTarget(mTarget.get());
            ctx->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
            ctx->beginPass();
            ctx->setRasterizerState(mRasterizer.get());
            ctx->setPrimitiveType(PrimitiveType::kTriangleList);
            ctx->setVSConstantBuffers(0, cbs);
            ctx->setPSConstantBuffers(0, cbs);

            ctx->setVertexShader(mFullscreenVS.get());
            ctx->setVertexDeclaration(mFullscreenDecl.get());
            ctx->setDepthStencilState(mNoDepth.get());
            ctx->setBlendState(mWboitResolveBlend.get());
            ctx->setPixelShader(mWboitResolvePS.get());
            PixelBuffers wboitSRVs;
            wboitSRVs.push_back(mWboitAccum->getPixelBuffer());
            wboitSRVs.push_back(mWboitReveal->getPixelBuffer());
            ctx->setPSPixelBuffers(0, wboitSRVs);
            drawVB(ctx, mFullscreenVB, sizeof(SceneVertex), 3);
            PixelBuffers nullSRVs(2, nullptr);
            ctx->setPSPixelBuffers(0, nullSRVs);
        }

        ctx->setVertexShader(mSceneVS.get());
        ctx->setVertexDeclaration(mSceneDecl.get());
        ctx->setDepthStencilState(mGlassDepth.get());
        ctx->setBlendState(mWindowBlend.get());
        ctx->setPixelShader(mWindowPS.get());
        drawVB(ctx, mWindowVB, sizeof(SceneVertex), mWindowVertexCount);

        const Real opacity = caseGlassOpacity();
        ctx->setBlendConstant(ColorRGBA(opacity, opacity, opacity, opacity));
        ctx->setBlendState(mCaseGlassBlend.get());
        ctx->setPixelShader(mCaseGlassPS.get());
        drawVB(ctx, mCaseGlassVB, sizeof(SceneVertex), mCaseGlassVertexCount);

        ctx->endPass();
        ctx->reset();

        if (mElapsed >= mNextLog)
        {
            mNextLog = mElapsed + 2.0f;
            T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : t = %.1f s, mode = %u, case glass blend constant %.3f",
                mElapsed, static_cast<uint32_t>(mBottleClearMode) + 1u, opacity);
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::renderBottlesWboit(RHIContext *ctx, const Matrix4 &viewProj, const ConstantBuffers &cbs)
    {
        switch (mBottleClearMode)
        {
        case BottleClearMode::kNormalMRT:
            {
                const ColorArray clearColors =
                {
                    ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f),
                    ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
                };
                mWboitTarget->clearColor(clearColors);
            }
            break;

        case BottleClearMode::kBugAlphaOne:
            {
                const ColorArray clearColors =
                {
                    ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f),
                    ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
                };
                mWboitTarget->clearColor(clearColors);
            }
            break;

        case BottleClearMode::kBugUniformZero:
            {
                mWboitTarget->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
            }
            break;

        case BottleClearMode::kClearRectWindow:
            {
                const ColorArray haze =
                {
                    ColorRGBA(0.32f, 0.08f, 0.42f, 0.85f),
                    ColorRGBA(0.58f, 0.58f, 0.58f, 1.0f),
                };
                mWboitTarget->clearColor(haze);
                const ClearRect rect = computeBottlesScreenRect(viewProj);
                if (!rect.isEmpty())
                {
                    mWboitTarget->clearColorRect(0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f), rect);
                    mWboitTarget->clearColorRect(1, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), rect);
                }
            }
            break;

        default:
            break;
        }

        ctx->setRenderTarget(mWboitTarget.get());
        ctx->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        ctx->beginPass();
        ctx->setRasterizerState(mRasterizer.get());
        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
        ctx->setVSConstantBuffers(0, cbs);
        ctx->setPSConstantBuffers(0, cbs);
        ctx->setVertexShader(mSceneVS.get());
        ctx->setVertexDeclaration(mSceneDecl.get());
        ctx->setDepthStencilState(mGlassDepth.get());
        ctx->setBlendState(mWboitAccumBlend.get());
        ctx->setPixelShader(mWboitAccumPS.get());
        drawVB(ctx, mBottleVB, sizeof(SceneVertex), mBottleVertexCount);
        ctx->endPass();
        ctx->reset();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onPostRender(RHIContext *ctx)
    {
        if (!mInitialized)
        {
            mInitialized = true;
            mReady = (mCamera != nullptr) && setup(ctx);
            if (!mReady)
            {
                teardown();
            }
        }
        if (!mReady)
        {
            return;
        }

        render(ctx);

        RenderTarget *dst = mCamera->getSrcRenderTarget();
        if (dst == nullptr)
        {
            dst = mCamera->getRenderTarget();
        }
        ctx->blit(mTarget.get(), dst);
    }
}
