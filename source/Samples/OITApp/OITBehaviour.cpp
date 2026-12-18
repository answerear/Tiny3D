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


#include "OITBehaviour.h"
#include "OITShaders.h"
#include "Input/T3DInput.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DTime.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHICapabilities.h"
#include "RHI/T3DRHIRenderer.h"
#include "Render/T3DRenderBufferDesc.h"
#include "Render/T3DStructuredBuffer.h"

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

        Real saturate(Real v)
        {
            return std::min(std::max(v, 0.0f), 1.0f);
        }

        Real smoothstep(Real e0, Real e1, Real x)
        {
            const Real t = saturate((x - e0) / (e1 - e0));
            return t * t * (3.0f - 2.0f * t);
        }

        Real hash1(int32_t x)
        {
            uint32_t h = static_cast<uint32_t>(x) * 374761393u + 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<Real>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
        }

        Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t)
        {
            const Real t2 = t * t;
            const Real t3 = t2 * t;
            return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
                + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
        }

        const ColorRGBA kClearColor(0.02f, 0.02f, 0.025f, 0.0f);
        const Vector3 kAmbient(0.12f, 0.1f, 0.09f);

        const Vector3 kLampPos[3] = { { -3.4f, 2.55f, 1.6f }, { -0.75f, 2.55f, 1.6f }, { 1.9f, 2.55f, 1.6f } };
        const Vector3 kLampColor(1.8f, 1.3f, 0.75f);
        const Real kLampRange = 5.5f;
        const Vector3 kCaseLightPos(6.3f, 3.0f, -0.3f);
        const Vector3 kCaseLightColor(1.4f, 1.45f, 1.6f);
        const Real kCaseLightRange = 4.5f;

        /// Window opening in the back wall (z = kBackWallZ)
        const Real kBackWallZ = 4.5f;
        const Real kWindowX0 = -3.2f, kWindowX1 = 3.2f, kWindowY0 = 1.3f, kWindowY1 = 3.3f;

        /// Display case: plinth below kCaseGlassY0, glass box up to kCaseGlassY1
        const Real kCaseX0 = 5.6f, kCaseX1 = 7.0f, kCaseZ0 = -0.65f, kCaseZ1 = 0.65f;
        const Real kCaseGlassY0 = 0.85f, kCaseGlassY1 = 2.25f;
        const Vector3 kCaseCenter(6.3f, 1.55f, 0.0f);
        /// Opacity of the case glass seen from afar, and the camera distances it fades between
        const Real kCaseGlassAlpha = 0.5f;
        const Real kCaseFadeNear = 1.7f, kCaseFadeFar = 3.0f;

        /// Rotating tray on the bar counter, under the middle lamp
        const Vector3 kTrayCenter(-0.9f, 1.14f, 1.6f);
        const Real kTrayRadius = 0.39f;
        const Real kTraySpeed = 0.5f;           // radians per second
        /// List nodes per screen pixel; fragments past the pool are dropped
        const uint32_t kOITNodesPerPixel = 3;

        /// Camera path: eye and look-at pairs, looped with Catmull-Rom
        struct Waypoint
        {
            Vector3 eye;
            Vector3 lookAt;
        };
        const Waypoint kPath[] =
        {
            { { -6.5f, 1.7f, -4.5f }, { -1.0f, 1.6f, 3.0f } },      // whole bar and window
            { { -2.0f, 1.65f, 0.35f }, { -0.9f, 1.25f, 1.6f } },    // glasses on the rotating tray
            { { -2.5f, 1.6f, -2.5f }, { 0.0f, 1.9f, 4.5f } },       // towards the window
            { { 0.5f, 1.5f, -1.0f }, { 0.0f, 2.1f, 4.5f } },        // window fills the view
            { { 3.0f, 1.6f, -2.0f }, { 6.3f, 1.4f, 0.0f } },        // case seen from afar
            { { 4.6f, 1.5f, -1.4f }, { 6.3f, 1.4f, 0.0f } },        // walking up to the case
            { { 5.2f, 1.45f, -1.05f }, { 6.3f, 1.3f, 0.0f } },      // right at the glass
            { { 4.0f, 1.7f, -3.5f }, { 4.0f, 1.4f, 2.0f } },        // leaving
            { { -1.0f, 1.8f, -4.5f }, { -2.0f, 1.6f, 3.0f } },
        };
        const uint32_t kPathCount = sizeof(kPath) / sizeof(kPath[0]);
        const Real kSegmentTime = 4.5f;

        const Vector3 kWood(0.32f, 0.17f, 0.08f);
        const Vector3 kWoodTop(0.42f, 0.23f, 0.11f);
        const Vector3 kDarkWood(0.2f, 0.11f, 0.06f);
        const Vector3 kBrass(0.7f, 0.55f, 0.22f);
        const Vector3 kPlaster(0.4f, 0.2f, 0.16f);

        const char *bottleClearModeName(OITBehaviour::BottleClearMode mode)
        {
            switch (mode)
            {
            case OITBehaviour::BottleClearMode::kNormalMRT:
                return "1: Normal G-16 MRT Clear [RT0=(0,0,0,0) alpha=0, RT1=(1,1,1,1)]";
            case OITBehaviour::BottleClearMode::kBugAlphaOne:
                return "2: Bug Compare - Alpha Hardcoded to 1 [RT0=(0,0,0,1) -> bottles turn dark]";
            case OITBehaviour::BottleClearMode::kBugUniformZero:
                return "3: Bug Compare - Uniform Clear(0) [RT1 reveal=0 -> background turns black]";
            case OITBehaviour::BottleClearMode::kClearRectWindow:
                return "4: Live G-16 clearColorRect [clears projected bottle rect inside purple tint]";
            default:
                return "Unknown";
            }
        }
    }

    //--------------------------------------------------------------------------

    OITBehaviour::OITBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    OITBehaviour::~OITBehaviour()
    {
        teardown();
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::setBottleClearMode(BottleClearMode mode)
    {
        if (mode == BottleClearMode::kClearRectWindow && mInitialized && !mSupportsClearRect)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "OIT : supportsClearColorRect is false on this backend, keeping mode %s.",
                bottleClearModeName(mBottleClearMode));
            return;
        }
        mBottleClearMode = mode;
        T3D_LOG_INFO(LOG_TAG_APP, "OIT : G-16 bottle WBOIT mode -> %s", bottleClearModeName(mBottleClearMode));
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onAwake()
    {
        mCamera = getGameObject()->getComponent<Camera>();
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onUpdate()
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
                T3D_LOG_INFO(LOG_TAG_APP, "OIT : camera tour %s", mPaused ? "PAUSED" : "RESUMED");
            }
        }

        // Time::deltaTime() is milliseconds
        if (!mPaused)
        {
            const Real dt = std::min(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
            mElapsed += dt;
        }

        const Real u = std::fmod(mElapsed / kSegmentTime, static_cast<Real>(kPathCount));
        const uint32_t i = static_cast<uint32_t>(u);
        const Real f = u - static_cast<Real>(i);
        const Waypoint &w0 = kPath[(i + kPathCount - 1) % kPathCount];
        const Waypoint &w1 = kPath[i % kPathCount];
        const Waypoint &w2 = kPath[(i + 1) % kPathCount];
        const Waypoint &w3 = kPath[(i + 2) % kPathCount];
        mEye = catmullRom(w0.eye, w1.eye, w2.eye, w3.eye, f);
        mLookAt = catmullRom(w0.lookAt, w1.lookAt, w2.lookAt, w3.lookAt, f);
        if (mCamera != nullptr)
        {
            mCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onDestroy()
    {
        teardown();
    }

    //--------------------------------------------------------------------------

    bool OITBehaviour::setup(RHIContext *ctx)
    {
        const RHICapabilities &caps = ctx->getCapabilities();
        const String &rendererName = T3D_AGENT.getActiveRHIRenderer()->getName();
        mGLFamily = (rendererName == RHIRenderer::OPENGL4);

        mDualSource = caps.supportsDualSourceBlend;
        if (!mDualSource)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "OIT : %s has no dual source blending, the stained glass only multiplies its transmittance into the scene and loses the light it scatters.",
                rendererName.c_str());
        }

        ShaderPtr dummy;
        mSceneVS = createOITShader(OITShader::kSceneVS, dummy);
        mDummyShaders.push_back(dummy);
        mScenePS = createOITShader(OITShader::kScenePS, dummy);
        mDummyShaders.push_back(dummy);
        mWindowPS = createOITShader(mDualSource ? OITShader::kWindowPS : OITShader::kWindowFallbackPS, dummy);
        mDummyShaders.push_back(dummy);
        mCaseGlassPS = createOITShader(OITShader::kCaseGlassPS, dummy);
        mDummyShaders.push_back(dummy);
        if (mSceneVS == nullptr || mScenePS == nullptr || mWindowPS == nullptr || mCaseGlassPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : shaders unavailable on %s, only Direct3D11 and OpenGL 4 are supported.",
                rendererName.c_str());
            return false;
        }

        // The copy into the camera target needs matching size and format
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

        mColorTex = T3D_TEXTURE_MGR.createRenderTexture("OITColor", width, height, colorFormat, 1, 1, 0, true);
        mDepthTex = T3D_TEXTURE_MGR.createRenderTexture("OITDepth", width, height, PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, true);
        if (mColorTex == nullptr || mDepthTex == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create the %ux%u color and depth render textures.", width, height);
            return false;
        }
        mTarget = RenderTarget::create(mColorTex, mDepthTex);
        if (mTarget == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create the render target.");
            return false;
        }

        VertexAttributes attribs;
        attribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        attribs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        attribs.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
        // D3D11 input layouts are validated against the bytecode they were created for
        mSceneDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attribs, mSceneVS.get());

        TArray<SceneVertex> opaque;
        TArray<SceneVertex> bottles;
        TArray<SceneVertex> window;
        TArray<SceneVertex> caseGlass;
        mBottleBounds.clear();
        buildBar(opaque, bottles, window, caseGlass, mBottleBounds);
        mOpaqueVertexCount = static_cast<uint32_t>(opaque.size());
        mBottleVertexCount = static_cast<uint32_t>(bottles.size());
        mWindowVertexCount = static_cast<uint32_t>(window.size());
        mCaseGlassVertexCount = static_cast<uint32_t>(caseGlass.size());
        mOpaqueVB = createVB(opaque);
        mBottleVB = createVB(bottles);
        mWindowVB = createVB(window);
        mCaseGlassVB = createVB(caseGlass);

        Buffer cb = allocBytes(sizeof(float) * 60);
        mSceneCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(kOITSceneParamsName, 0, cb, MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
        cb.release();

        // Glass panes and the lamp shades are seen from both sides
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
            // dst = scatter + dst * transmittance, per channel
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

        // dst = glass * c + dst * (1 - c); c comes from setBlendConstant every frame
        BlendDesc caseBlend;
        BlendDesc::RTBlendDesc &glass = caseBlend.RenderTargetStates[0];
        glass.BlendEnable = true;
        glass.SrcBlend = BlendFactor::kBlendConstant;
        glass.DestBlend = BlendFactor::kOneMinusBlendConstant;
        glass.SrcBlendAlpha = BlendFactor::kZero;
        glass.DstBlendAlpha = BlendFactor::kOne;
        mCaseGlassBlend = T3D_RENDER_STATE_MGR.loadBlendState(caseBlend);

        const bool ok = (mSceneDecl != nullptr && mOpaqueVB != nullptr && mBottleVB != nullptr && mWindowVB != nullptr && mCaseGlassVB != nullptr
            && mSceneCB != nullptr && mRasterizer != nullptr && mOpaqueDepth != nullptr && mGlassDepth != nullptr && mNoDepth != nullptr
            && mOpaqueBlend != nullptr && mWindowBlend != nullptr && mCaseGlassBlend != nullptr);
        if (ok)
        {
            T3D_LOG_INFO(LOG_TAG_APP, "OIT : %ux%u %s, %u opaque / %u WBOIT bottle / %u stained glass / %u display case vertices, stained glass uses %s, display case glass fades with the blend constant.",
                width, height, PixelFormatUtil::getName(colorFormat), mOpaqueVertexCount, mBottleVertexCount, mWindowVertexCount, mCaseGlassVertexCount,
                mDualSource ? "dual source blending (One, Src1Color)" : "multiply blending (Zero, SrcColor)");
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create buffers or render states.");
        }
        return ok && setupTray(ctx, width, height) && setupWboit(ctx, width, height);
    }

    //--------------------------------------------------------------------------

    bool OITBehaviour::setupWboit(RHIContext *ctx, uint32_t width, uint32_t height)
    {
        (void)ctx;

        ShaderPtr dummy;
        mWboitAccumPS = createOITShader(OITShader::kWboitAccumPS, dummy);
        mDummyShaders.push_back(dummy);
        mWboitResolvePS = createOITShader(OITShader::kWboitResolvePS, dummy);
        mDummyShaders.push_back(dummy);

        mWboitAccum = T3D_TEXTURE_MGR.createRenderTexture("OITWboitAccum", width, height,
            PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, true);
        mWboitReveal = T3D_TEXTURE_MGR.createRenderTexture("OITWboitReveal", width, height,
            PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
        if (mWboitAccum != nullptr && mWboitReveal != nullptr)
        {
            RenderTextures wboitColors;
            wboitColors.push_back(mWboitAccum);
            wboitColors.push_back(mWboitReveal);
            mWboitTarget = RenderTarget::create(wboitColors, mDepthTex);
        }

        // Independent per-RT blending for 2-attachment WBOIT:
        // RT0 (accum, RGBA16F): additive (One, One) on both RGB and Alpha
        // RT1 (reveal, RGBA8):  multiplicative (Zero, OneMinusSrcColor) -> prod(1 - alpha)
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

        // Composite onto opaque bar: dst = avgColor * (1 - reveal) + dst * reveal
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
                "OIT : %zu colored bottles use 2-RT WBOIT (RT0=RGBA16F accum, RT1=RGBA8 reveal, shared depth). "
                "Keys: [1] Normal G-16 MRT clear, [2] Bug: alpha=1, [3] Bug: uniform clear(0), [4] Live clearColorRect, [G] Cycle, [P] Pause.",
                mBottleBounds.size());
            T3D_LOG_INFO(LOG_TAG_APP, "OIT : active G-16 bottle WBOIT mode -> %s",
                bottleClearModeName(mBottleClearMode));
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to initialize 2-RT WBOIT resources for bottles.");
        }
        return true;
    }

    //--------------------------------------------------------------------------

    bool OITBehaviour::setupTray(RHIContext *ctx, uint32_t width, uint32_t height)
    {
        const RHICapabilities &caps = ctx->getCapabilities();
        const String &rendererName = T3D_AGENT.getActiveRHIRenderer()->getName();

        ShaderPtr dummy;
        mGlassVS = createOITShader(OITShader::kGlassVS, dummy);
        mDummyShaders.push_back(dummy);
        mFullscreenVS = createOITShader(OITShader::kFullscreenVS, dummy);
        mDummyShaders.push_back(dummy);
        mGlassFallbackPS = createOITShader(OITShader::kGlassFallbackPS, dummy);
        mDummyShaders.push_back(dummy);
        if (mGlassVS == nullptr || mFullscreenVS == nullptr || mGlassFallbackPS == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : tray shaders unavailable on %s.", rendererName.c_str());
            return false;
        }

        VertexAttributes glassAttribs;
        glassAttribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        glassAttribs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        glassAttribs.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT4,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
        mGlassDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(glassAttribs, mGlassVS.get());

        VertexAttributes fullscreenAttribs;
        fullscreenAttribs.push_back(VertexAttribute(0, 0, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_POSITION, 0));
        fullscreenAttribs.push_back(VertexAttribute(0, sizeof(Vector3), VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_NORMAL, 0));
        fullscreenAttribs.push_back(VertexAttribute(0, sizeof(Vector3) * 2, VertexAttribute::Type::E_VAT_FLOAT3,
            VertexAttribute::Semantic::E_VAS_DIFFUSE, 0));
        mFullscreenDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(fullscreenAttribs, mFullscreenVS.get());

        TArray<GlassVertex> tray;
        TArray<GlassVertex> glass;
        buildTray(tray, glass);
        mTrayVertexCount = static_cast<uint32_t>(tray.size());
        mGlassVertexCount = static_cast<uint32_t>(glass.size());
        mTrayVB = createVB(tray);
        mGlassVB = createVB(glass);

        // One triangle that covers the whole viewport
        const TArray<SceneVertex> fullscreen =
        {
            { { -1.0f, -1.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
            { { -1.0f, 3.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
            { { 3.0f, -1.0f, 0.0f }, Vector3::ZERO, Vector3::ZERO },
        };
        mFullscreenVB = createVB(fullscreen);

        Buffer cb = allocBytes(sizeof(float) * 20);
        mGlassCB = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(kOITGlassParamsName, 1, cb, MemoryType::kBoth, Usage::kDynamic, kCPUWrite);
        cb.release();

        BlendDesc alphaBlend;
        alphaBlend.RenderTargetStates[0].BlendEnable = true;
        mAlphaBlend = T3D_RENDER_STATE_MGR.loadBlendState(alphaBlend);

        if (mGlassDecl == nullptr || mFullscreenDecl == nullptr || mTrayVB == nullptr || mGlassVB == nullptr
            || mFullscreenVB == nullptr || mGlassCB == nullptr || mAlphaBlend == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create the tray buffers.");
            return false;
        }

        if (!caps.supportsPixelShaderUnorderedAccess)
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "OIT : %s has no pixel shader UAVs, the glasses on the tray fall back to alpha blending in draw order and overlap wrongly as the tray turns.",
                rendererName.c_str());
            return true;
        }

        mUseUAVClear = caps.supportsUnorderedAccessClear;
        if (!mUseUAVClear)
        {
            mOITClearPS = createOITShader(OITShader::kOITClearPS, dummy);
            mDummyShaders.push_back(dummy);
        }
        mOITBuildPS = createOITShader(OITShader::kOITBuildPS, dummy);
        mDummyShaders.push_back(dummy);
        mOITResolvePS = createOITShader(OITShader::kOITResolvePS, dummy);
        mDummyShaders.push_back(dummy);

        mOITHeads = T3D_TEXTURE_MGR.createRenderTexture("OITHeads", width, height, PixelFormat::E_PF_R32_UINT,
            1, 1, 0, false, kCPUNone, kGPUUnorderedAccess);

        mOITCapacity = width * height * kOITNodesPerPixel;
        StructuredBufferDesc nodes;
        nodes.kind = StructuredBufferKind::kStructured;
        nodes.elementSize = kOITNodeSize;
        nodes.elementCount = mOITCapacity;
        nodes.hasCounter = true;
        mOITNodes = T3D_RENDER_BUFFER_MGR.loadStructuredBuffer(nodes, MemoryType::kVRAM, Usage::kStatic, kCPUNone, kGPUUnorderedAccess);

        // The pixel-shader clear writes the UAV only and leaves the color target alone
        if (!mUseUAVClear)
        {
            BlendDesc noColor;
            noColor.RenderTargetStates[0].ColorMask = 0;
            mNoColorBlend = T3D_RENDER_STATE_MGR.loadBlendState(noColor);
        }

        // dst = sorted glass color + dst * transmittance
        BlendDesc resolve;
        BlendDesc::RTBlendDesc &rt = resolve.RenderTargetStates[0];
        rt.BlendEnable = true;
        rt.SrcBlend = BlendFactor::kOne;
        rt.DestBlend = BlendFactor::kSrcAlpha;
        rt.SrcBlendAlpha = BlendFactor::kZero;
        rt.DstBlendAlpha = BlendFactor::kOne;
        mResolveBlend = T3D_RENDER_STATE_MGR.loadBlendState(resolve);

        const bool clearReady = mUseUAVClear || (mOITClearPS != nullptr && mNoColorBlend != nullptr);
        mOIT = (clearReady && mOITBuildPS != nullptr && mOITResolvePS != nullptr && mOITHeads != nullptr
            && mOITNodes != nullptr && mNoDepth != nullptr && mResolveBlend != nullptr);
        if (mOIT)
        {
            T3D_LOG_INFO(LOG_TAG_APP, "OIT : tray with %u glass vertices uses per pixel linked lists, heads %ux%u R32_UINT at u%u, %u nodes x %u bytes with a counter at u%u. Head pointers are cleared with %s.",
                mGlassVertexCount, width, height, kOITHeadSlot, mOITCapacity, kOITNodeSize, kOITNodeSlot,
                mUseUAVClear ? "clearUnorderedAccess" : "a fullscreen pixel shader");
        }
        else
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "OIT : failed to create the per pixel list resources, the tray glasses fall back to alpha blending.");
        }
        return true;
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::teardown()
    {
        mReady = false;
        mWboit = false;
        mOIT = false;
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

        if (mOITHeads != nullptr)
        {
            T3D_TEXTURE_MGR.unload(mOITHeads);
            mOITHeads = nullptr;
        }
        mOITNodes = nullptr;
        mAlphaBlend = nullptr;
        mResolveBlend = nullptr;
        mNoColorBlend = nullptr;
        mNoDepth = nullptr;
        mGlassCB = nullptr;
        mFullscreenVB = nullptr;
        mGlassVB = nullptr;
        mTrayVB = nullptr;
        mFullscreenDecl = nullptr;
        mGlassDecl = nullptr;
        mGlassFallbackPS = nullptr;
        mOITResolvePS = nullptr;
        mOITBuildPS = nullptr;
        mOITClearPS = nullptr;
        mFullscreenVS = nullptr;
        mGlassVS = nullptr;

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
        mGlassDepth = nullptr;
        mOpaqueDepth = nullptr;
        mRasterizer = nullptr;
        mSceneCB = nullptr;
        mCaseGlassVB = nullptr;
        mWindowVB = nullptr;
        mOpaqueVB = nullptr;
        mSceneDecl = nullptr;
        mCaseGlassPS = nullptr;
        mWindowPS = nullptr;
        mScenePS = nullptr;
        mSceneVS = nullptr;
        mDummyShaders.clear();
    }

    //--------------------------------------------------------------------------

    template <typename V>
    VertexBufferPtr OITBehaviour::createVB(const TArray<V> &vertices) const
    {
        Buffer data = wrapBytes(const_cast<V *>(vertices.data()), sizeof(V) * vertices.size());
        VertexBufferPtr vb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(sizeof(V), static_cast<uint32_t>(vertices.size()),
            data, MemoryType::kBoth, Usage::kImmutable, kCPUNone);
        data.Data = nullptr;
        return vb;
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::buildBar(TArray<SceneVertex> &opaque, TArray<SceneVertex> &bottles,
        TArray<SceneVertex> &window, TArray<SceneVertex> &caseGlass,
        TArray<BottleBounds> &bottleBounds) const
    {
        auto addQuad = [](TArray<SceneVertex> &out, const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d,
            const Vector3 &n, const Vector3 &color)
        {
            for (const Vector3 *p : { &a, &b, &c, &a, &c, &d })
            {
                out.push_back({ *p, n, color });
            }
        };
        // Axis aligned box; 'unlit' boxes get no normal and a fixed brightness per face
        auto addBox = [&addQuad](TArray<SceneVertex> &out, const Vector3 &lo, const Vector3 &hi, const Vector3 &color, bool unlit)
        {
            const Real x0 = lo.x(), y0 = lo.y(), z0 = lo.z(), x1 = hi.x(), y1 = hi.y(), z1 = hi.z();
            auto n = [unlit](Real x, Real y, Real z) { return unlit ? Vector3::ZERO : Vector3(x, y, z); };
            auto c = [unlit, &color](Real shade) { return unlit ? color * shade : color; };
            addQuad(out, { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 }, n(0, 0, -1), c(0.85f));
            addQuad(out, { x1, y0, z1 }, { x0, y0, z1 }, { x0, y1, z1 }, { x1, y1, z1 }, n(0, 0, 1), c(0.85f));
            addQuad(out, { x0, y0, z1 }, { x0, y0, z0 }, { x0, y1, z0 }, { x0, y1, z1 }, n(-1, 0, 0), c(0.7f));
            addQuad(out, { x1, y0, z0 }, { x1, y0, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, n(1, 0, 0), c(0.7f));
            addQuad(out, { x0, y1, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x0, y1, z1 }, n(0, 1, 0), c(1.0f));
            addQuad(out, { x0, y0, z1 }, { x1, y0, z1 }, { x1, y0, z0 }, { x0, y0, z0 }, n(0, -1, 0), c(0.6f));
        };
        // Square beam from p0 to p1
        auto addBeam = [&addQuad](TArray<SceneVertex> &out, const Vector3 &p0, const Vector3 &p1, Real thickness, const Vector3 &color)
        {
            Vector3 d = p1 - p0;
            d.normalize();
            const Vector3 ref = (std::abs(d.y()) < 0.9f) ? Vector3::UP : Vector3(1.0f, 0.0f, 0.0f);
            Vector3 s = ref.cross(d);
            s.normalize();
            Vector3 u = d.cross(s);
            u.normalize();
            const Vector3 hs = s * (thickness * 0.5f);
            const Vector3 hu = u * (thickness * 0.5f);
            addQuad(out, p0 - hs - hu, p1 - hs - hu, p1 + hs - hu, p0 + hs - hu, -u, color);
            addQuad(out, p0 + hs + hu, p1 + hs + hu, p1 - hs + hu, p0 - hs + hu, u, color);
            addQuad(out, p0 - hs + hu, p1 - hs + hu, p1 - hs - hu, p0 - hs - hu, -s, color);
            addQuad(out, p0 + hs - hu, p1 + hs - hu, p1 + hs + hu, p0 + hs + hu, s, color);
        };
        // Solid of revolution around a vertical axis; profile is (radius, height) from bottom to top
        auto addLathe = [](TArray<SceneVertex> &out, const Vector3 &base, std::initializer_list<std::pair<Real, Real>> profile,
            const Vector3 &color, bool unlit)
        {
            const uint32_t segments = 20;
            const TArray<std::pair<Real, Real>> pts(profile);
            for (size_t k = 0; k + 1 < pts.size(); ++k)
            {
                const Real r0 = pts[k].first, y0 = pts[k].second, r1 = pts[k + 1].first, y1 = pts[k + 1].second;
                // Outward normal of the profile segment in the (radius, height) plane
                Real nr = y1 - y0, ny = r0 - r1;
                const Real len = std::sqrt(nr * nr + ny * ny);
                if (len < 1e-6f)
                {
                    continue;
                }
                nr /= len;
                ny /= len;
                for (uint32_t i = 0; i < segments; ++i)
                {
                    const Real a0 = Math::TWO_PI * static_cast<Real>(i) / segments;
                    const Real a1 = Math::TWO_PI * static_cast<Real>(i + 1) / segments;
                    const Real c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
                    const Vector3 p00 = base + Vector3(r0 * c0, y0, r0 * s0);
                    const Vector3 p01 = base + Vector3(r0 * c1, y0, r0 * s1);
                    const Vector3 p10 = base + Vector3(r1 * c0, y1, r1 * s0);
                    const Vector3 p11 = base + Vector3(r1 * c1, y1, r1 * s1);
                    const Vector3 n0 = unlit ? Vector3::ZERO : Vector3(nr * c0, ny, nr * s0);
                    const Vector3 n1 = unlit ? Vector3::ZERO : Vector3(nr * c1, ny, nr * s1);
                    out.push_back({ p00, n0, color });
                    out.push_back({ p01, n1, color });
                    out.push_back({ p11, n1, color });
                    out.push_back({ p00, n0, color });
                    out.push_back({ p11, n1, color });
                    out.push_back({ p10, n0, color });
                }
            }
        };
        auto addBottle = [&addLathe, &bottleBounds](TArray<SceneVertex> &out, const Vector3 &base, Real height, Real radius, const Vector3 &color)
        {
            const Real h = height;
            const Real r = radius;
            addLathe(out, base, { { 0.0f, 0.0f }, { r, 0.0f }, { r, h * 0.62f }, { r * 0.8f, h * 0.7f },
                { r * 0.32f, h * 0.78f }, { r * 0.3f, h * 0.97f }, { r * 0.36f, h * 0.98f }, { r * 0.36f, h }, { 0.0f, h } }, color, false);
            bottleBounds.push_back({
                Vector3(base.x() - r, base.y(), base.z() - r),
                Vector3(base.x() + r, base.y() + h, base.z() + r)
            });
        };

        // Room: plank floor, plaster walls with wood panelling below, dark ceiling
        const Real roomX0 = -9.0f, roomX1 = 9.0f, roomZ0 = -7.0f, roomY1 = 3.6f;
        {
            int32_t k = 0;
            for (Real z = roomZ0; z < kBackWallZ - 1e-3f; z += 0.25f, ++k)
            {
                const Real z1 = std::min(z + 0.25f, kBackWallZ);
                const Vector3 c = kDarkWood * (0.8f + 0.4f * hash1(k));
                addQuad(opaque, { roomX0, 0.0f, z }, { roomX0, 0.0f, z1 }, { roomX1, 0.0f, z1 }, { roomX1, 0.0f, z }, Vector3::UP, c);
            }
            addQuad(opaque, { roomX0, roomY1, roomZ0 }, { roomX1, roomY1, roomZ0 }, { roomX1, roomY1, kBackWallZ }, { roomX0, roomY1, kBackWallZ },
                -Vector3::UP, Vector3(0.12f, 0.1f, 0.09f));

            auto wall = [&](const Vector3 &a, const Vector3 &b, const Vector3 &n)
            {
                // a and b are the bottom corners, the wall spans the full height
                const Vector3 up1(0.0f, 1.0f, 0.0f);
                const Vector3 up2(0.0f, roomY1, 0.0f);
                addQuad(opaque, a, b, b + up1, a + up1, n, kWood * 0.8f);
                addQuad(opaque, a + up1, b + up1, b + up2, a + up2, n, kPlaster);
            };
            wall({ roomX0, 0.0f, kBackWallZ }, { roomX0, 0.0f, roomZ0 }, Vector3(1.0f, 0.0f, 0.0f));
            wall({ roomX1, 0.0f, roomZ0 }, { roomX1, 0.0f, kBackWallZ }, Vector3(-1.0f, 0.0f, 0.0f));
            wall({ roomX0, 0.0f, roomZ0 }, { roomX1, 0.0f, roomZ0 }, Vector3(0.0f, 0.0f, 1.0f));
        }

        // Back wall around the window opening, with a deep reveal
        {
            const Vector3 n(0.0f, 0.0f, -1.0f);
            const Real z = kBackWallZ;
            const Real depth = 0.3f;
            auto rect = [&](Real x0, Real y0, Real x1, Real y1, const Vector3 &color)
            {
                addQuad(opaque, { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z }, n, color);
            };
            rect(roomX0, 1.0f, kWindowX0, roomY1, kPlaster);
            rect(kWindowX1, 1.0f, roomX1, roomY1, kPlaster);
            rect(kWindowX0, kWindowY1, kWindowX1, roomY1, kPlaster);
            rect(kWindowX0, 1.0f, kWindowX1, kWindowY0, kPlaster);
            rect(roomX0, 0.0f, roomX1, 1.0f, kWood * 0.8f);
            const Vector3 reveal = kPlaster * 0.9f;
            addQuad(opaque, { kWindowX0, kWindowY0, z }, { kWindowX1, kWindowY0, z }, { kWindowX1, kWindowY0, z + depth },
                { kWindowX0, kWindowY0, z + depth }, Vector3::UP, reveal);
            addQuad(opaque, { kWindowX0, kWindowY1, z }, { kWindowX1, kWindowY1, z }, { kWindowX1, kWindowY1, z + depth },
                { kWindowX0, kWindowY1, z + depth }, -Vector3::UP, reveal);
            addQuad(opaque, { kWindowX0, kWindowY0, z }, { kWindowX0, kWindowY1, z }, { kWindowX0, kWindowY1, z + depth },
                { kWindowX0, kWindowY0, z + depth }, Vector3(1.0f, 0.0f, 0.0f), reveal);
            addQuad(opaque, { kWindowX1, kWindowY0, z }, { kWindowX1, kWindowY1, z }, { kWindowX1, kWindowY1, z + depth },
                { kWindowX1, kWindowY0, z + depth }, Vector3(-1.0f, 0.0f, 0.0f), reveal);
        }

        // Sunlit yard behind the window, unlit and bright: white garden wall under a blue sky,
        // a green hedge and grey stone columns. Through the clear pane they keep their colors,
        // through the red pane the sky and the hedge go dark while the white wall turns red.
        {
            const Real zFar = 10.0f;
            addQuad(opaque, { -12.0f, 2.6f, zFar }, { 12.0f, 2.6f, zFar }, { 12.0f, 8.0f, zFar }, { -12.0f, 8.0f, zFar },
                Vector3::ZERO, Vector3(0.45f, 0.68f, 0.95f));
            addQuad(opaque, { -12.0f, -0.5f, zFar }, { 12.0f, -0.5f, zFar }, { 12.0f, 2.6f, zFar }, { -12.0f, 2.6f, zFar },
                Vector3::ZERO, Vector3(0.96f, 0.94f, 0.88f));
            addQuad(opaque, { -12.0f, 0.0f, kBackWallZ }, { 12.0f, 0.0f, kBackWallZ }, { 12.0f, 0.0f, zFar }, { -12.0f, 0.0f, zFar },
                Vector3::ZERO, Vector3(0.72f, 0.7f, 0.64f));
            addBox(opaque, { -12.0f, 0.0f, 8.6f }, { 12.0f, 2.0f, 9.4f }, Vector3(0.22f, 0.6f, 0.2f), true);
            for (Real x : { -4.2f, -1.6f, 1.0f, 3.6f })
            {
                addBox(opaque, { x - 0.3f, 0.0f, 6.8f }, { x + 0.3f, 6.0f, 7.4f }, Vector3(0.62f, 0.6f, 0.57f), true);
            }
        }

        // Stained glass: 4 x 2 panes in lead cames, one clear pane for reference
        {
            const Vector3 tints[2][4] =
            {
                { { 0.92f, 0.16f, 0.12f }, { 0.95f, 0.62f, 0.12f }, { 0.9f, 0.9f, 0.88f }, { 0.15f, 0.35f, 0.95f } },
                { { 0.15f, 0.35f, 0.95f }, { 0.2f, 0.8f, 0.3f }, { 0.92f, 0.16f, 0.12f }, { 0.62f, 0.2f, 0.88f } },
            };
            const Real z = kBackWallZ + 0.12f;
            const Real w = (kWindowX1 - kWindowX0) / 4.0f;
            const Real h = (kWindowY1 - kWindowY0) / 2.0f;
            for (uint32_t row = 0; row < 2; ++row)
            {
                for (uint32_t col = 0; col < 4; ++col)
                {
                    const Real x0 = kWindowX0 + w * col, x1 = x0 + w;
                    const Real y1 = kWindowY1 - h * row, y0 = y1 - h;
                    addQuad(window, { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z }, Vector3(0.0f, 0.0f, -1.0f), tints[row][col]);
                }
            }
            const Vector3 lead(0.06f, 0.06f, 0.07f);
            for (uint32_t col = 0; col <= 4; ++col)
            {
                const Real x = kWindowX0 + w * col;
                addBox(opaque, { x - 0.035f, kWindowY0, z - 0.03f }, { x + 0.035f, kWindowY1, z + 0.03f }, lead, false);
            }
            for (uint32_t row = 0; row <= 2; ++row)
            {
                const Real y = kWindowY0 + h * row;
                addBox(opaque, { kWindowX0, y - 0.035f, z - 0.03f }, { kWindowX1, y + 0.035f, z + 0.03f }, lead, false);
            }
        }

        // Back counter below the window with two overlapping rows of translucent colored glass bottles (WBOIT)
        {
            addBox(opaque, { -6.0f, 0.0f, 3.9f }, { 6.0f, 1.0f, kBackWallZ }, kDarkWood, false);
            addBox(opaque, { -6.05f, 1.0f, 3.85f }, { 6.05f, 1.04f, kBackWallZ }, kWoodTop * 0.8f, false);
            const Vector3 colors[] =
            {
                { 0.12f, 0.72f, 0.24f }, { 0.92f, 0.52f, 0.08f }, { 0.85f, 0.12f, 0.16f }, { 0.72f, 0.88f, 0.84f }, { 0.18f, 0.55f, 0.95f },
            };
            int32_t k = 0;
            for (Real x = -5.6f; x < 5.7f; x += 0.42f, ++k)
            {
                const Real height = 0.34f + 0.12f * hash1(k * 3 + 1);
                const Real radius = 0.048f + 0.014f * hash1(k * 5 + 2);
                addBottle(bottles, { x, 1.04f, 4.24f + 0.08f * hash1(k * 7) }, height, radius, colors[k % 5]);
            }
            // Front staggered row so bottles overlap in depth across every camera angle
            k = 0;
            for (Real x = -5.38f; x < 5.45f; x += 0.62f, ++k)
            {
                const Real height = 0.28f + 0.09f * hash1(k * 11 + 3);
                const Real radius = 0.044f + 0.012f * hash1(k * 13 + 5);
                addBottle(bottles, { x, 1.04f, 3.98f + 0.06f * hash1(k * 17) }, height, radius, colors[(k + 2) % 5]);
            }
        }

        // Bar counter with a brass foot rail, stools and a few bottles on top
        {
            addBox(opaque, { -5.0f, 0.0f, 1.2f }, { 3.5f, 1.08f, 2.0f }, kWood, false);
            addBox(opaque, { -5.1f, 1.08f, 1.05f }, { 3.6f, 1.14f, 2.1f }, kWoodTop, false);
            addBeam(opaque, { -5.0f, 0.22f, 1.05f }, { 3.5f, 0.22f, 1.05f }, 0.05f, kBrass);
            for (Real x : { -4.0f, -2.5f, -1.0f, 0.5f, 2.0f })
            {
                const Vector3 base(x, 0.0f, 0.5f);
                addLathe(opaque, base, { { 0.0f, 0.0f }, { 0.22f, 0.0f }, { 0.22f, 0.03f }, { 0.04f, 0.04f }, { 0.04f, 0.74f }, { 0.0f, 0.74f } },
                    kBrass * 0.8f, false);
                addLathe(opaque, base, { { 0.0f, 0.74f }, { 0.2f, 0.74f }, { 0.21f, 0.79f }, { 0.18f, 0.83f }, { 0.0f, 0.83f } },
                    Vector3(0.45f, 0.06f, 0.05f), false);
            }
            addBottle(bottles, { -3.9f, 1.14f, 1.6f }, 0.36f, 0.052f, Vector3(0.12f, 0.72f, 0.24f));
            addBottle(bottles, { -3.72f, 1.14f, 1.78f }, 0.32f, 0.048f, Vector3(0.85f, 0.12f, 0.16f));
            addBottle(bottles, { -1.6f, 1.14f, 1.75f }, 0.32f, 0.055f, Vector3(0.92f, 0.52f, 0.08f));
            addBottle(bottles, { 1.2f, 1.14f, 1.5f }, 0.38f, 0.048f, Vector3(0.85f, 0.12f, 0.16f));
            addBottle(bottles, { 1.38f, 1.14f, 1.68f }, 0.33f, 0.046f, Vector3(0.18f, 0.55f, 0.95f));
            for (Real x : { -2.9f, -0.2f, 2.6f })
            {
                addLathe(opaque, { x, 1.14f, 1.45f }, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.045f, 0.1f }, { 0.0f, 0.1f } },
                    Vector3(0.55f, 0.58f, 0.56f), false);
            }
        }

        // Pendant lamps over the bar: cord, brass shade, glowing bulb
        for (const Vector3 &p : kLampPos)
        {
            addBeam(opaque, p + Vector3(0.0f, 0.3f, 0.0f), Vector3(p.x(), roomY1, p.z()), 0.015f, Vector3(0.05f, 0.05f, 0.05f));
            addLathe(opaque, p + Vector3(0.0f, -0.02f, 0.0f), { { 0.24f, 0.0f }, { 0.12f, 0.2f }, { 0.04f, 0.32f }, { 0.0f, 0.32f } },
                Vector3(0.18f, 0.32f, 0.22f), false);
            addLathe(opaque, p + Vector3(0.0f, -0.07f, 0.0f), { { 0.0f, 0.0f }, { 0.06f, 0.03f }, { 0.07f, 0.08f }, { 0.04f, 0.13f }, { 0.0f, 0.14f } },
                Vector3(1.0f, 0.86f, 0.6f), true);
        }

        // Display case: wooden plinth, brass frame, a trophy and two bottles inside
        {
            addBox(opaque, { kCaseX0, 0.0f, kCaseZ0 }, { kCaseX1, kCaseGlassY0, kCaseZ1 }, kDarkWood, false);
            addBox(opaque, { kCaseLightPos.x() - 0.2f, roomY1 - 0.05f, kCaseLightPos.z() - 0.2f },
                { kCaseLightPos.x() + 0.2f, roomY1, kCaseLightPos.z() + 0.2f }, Vector3(0.95f, 0.97f, 1.0f), true);

            const Real t = 0.035f;
            const Vector3 corners[4] = { { kCaseX0, 0.0f, kCaseZ0 }, { kCaseX1, 0.0f, kCaseZ0 }, { kCaseX1, 0.0f, kCaseZ1 }, { kCaseX0, 0.0f, kCaseZ1 } };
            for (uint32_t i = 0; i < 4; ++i)
            {
                const Vector3 &a = corners[i];
                const Vector3 &b = corners[(i + 1) % 4];
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY0, 0.0f), a + Vector3(0.0f, kCaseGlassY1, 0.0f), t, kBrass);
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY0, 0.0f), b + Vector3(0.0f, kCaseGlassY0, 0.0f), t, kBrass);
                addBeam(opaque, a + Vector3(0.0f, kCaseGlassY1, 0.0f), b + Vector3(0.0f, kCaseGlassY1, 0.0f), t, kBrass);
            }

            addLathe(opaque, { 6.0f, kCaseGlassY0, -0.1f }, { { 0.0f, 0.0f }, { 0.14f, 0.0f }, { 0.14f, 0.06f }, { 0.04f, 0.1f },
                { 0.035f, 0.32f }, { 0.08f, 0.36f }, { 0.16f, 0.5f }, { 0.17f, 0.62f }, { 0.0f, 0.62f } }, Vector3(0.85f, 0.62f, 0.18f), false);
            addLathe(opaque, { 6.6f, kCaseGlassY0, 0.2f }, { { 0.0f, 0.0f }, { 0.12f, 0.0f }, { 0.14f, 0.12f }, { 0.1f, 0.26f },
                { 0.035f, 0.32f }, { 0.035f, 0.42f }, { 0.06f, 0.44f }, { 0.0f, 0.5f } }, Vector3(0.5f, 0.04f, 0.06f), false);
            addBottle(bottles, { 6.7f, kCaseGlassY0, -0.35f }, 0.42f, 0.06f, Vector3(0.92f, 0.52f, 0.08f));

            // Far panes first: the camera always looks at the case from the -x / -z side
            const Vector3 tint(0.55f, 0.68f, 0.66f);
            const Real y0 = kCaseGlassY0, y1 = kCaseGlassY1;
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ1 }, { kCaseX1, y0, kCaseZ1 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 },
                Vector3(0.0f, 0.0f, 1.0f), tint);
            addQuad(caseGlass, { kCaseX1, y0, kCaseZ0 }, { kCaseX1, y0, kCaseZ1 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX1, y1, kCaseZ0 },
                Vector3(1.0f, 0.0f, 0.0f), tint);
            addQuad(caseGlass, { kCaseX0, y1, kCaseZ0 }, { kCaseX1, y1, kCaseZ0 }, { kCaseX1, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 },
                Vector3::UP, tint);
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ0 }, { kCaseX0, y0, kCaseZ1 }, { kCaseX0, y1, kCaseZ1 }, { kCaseX0, y1, kCaseZ0 },
                Vector3(-1.0f, 0.0f, 0.0f), tint);
            addQuad(caseGlass, { kCaseX0, y0, kCaseZ0 }, { kCaseX1, y0, kCaseZ0 }, { kCaseX1, y1, kCaseZ0 }, { kCaseX0, y1, kCaseZ0 },
                Vector3(0.0f, 0.0f, -1.0f), tint);
        }
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::buildTray(TArray<GlassVertex> &tray, TArray<GlassVertex> &glass) const
    {
        // Solid of revolution in tray space (origin at the tray center on the counter top);
        // profile is (radius, height) from bottom to top
        auto addLathe = [](TArray<GlassVertex> &out, const Vector3 &base, std::initializer_list<std::pair<Real, Real>> profile,
            const Vector3 &color, float alpha)
        {
            const uint32_t segments = 28;
            const TArray<std::pair<Real, Real>> pts(profile);
            for (size_t k = 0; k + 1 < pts.size(); ++k)
            {
                const Real r0 = pts[k].first, y0 = pts[k].second, r1 = pts[k + 1].first, y1 = pts[k + 1].second;
                Real nr = y1 - y0, ny = r0 - r1;
                const Real len = std::sqrt(nr * nr + ny * ny);
                if (len < 1e-6f)
                {
                    continue;
                }
                nr /= len;
                ny /= len;
                for (uint32_t i = 0; i < segments; ++i)
                {
                    const Real a0 = Math::TWO_PI * static_cast<Real>(i) / segments;
                    const Real a1 = Math::TWO_PI * static_cast<Real>(i + 1) / segments;
                    const Real c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
                    const Vector3 p00 = base + Vector3(r0 * c0, y0, r0 * s0);
                    const Vector3 p01 = base + Vector3(r0 * c1, y0, r0 * s1);
                    const Vector3 p10 = base + Vector3(r1 * c0, y1, r1 * s0);
                    const Vector3 p11 = base + Vector3(r1 * c1, y1, r1 * s1);
                    const Vector3 n0(nr * c0, ny, nr * s0);
                    const Vector3 n1(nr * c1, ny, nr * s1);
                    const float rgba[4] = { color.x(), color.y(), color.z(), alpha };
                    for (const auto &v : { std::make_pair(p00, n0), std::make_pair(p01, n1), std::make_pair(p11, n1),
                        std::make_pair(p00, n0), std::make_pair(p11, n1), std::make_pair(p10, n0) })
                    {
                        out.push_back({ v.first, v.second, { rgba[0], rgba[1], rgba[2], rgba[3] } });
                    }
                }
            }
        };

        // Brushed metal tray with a raised rim; the glasses stand on its floor
        const Real floor = 0.012f;
        addLathe(tray, Vector3::ZERO, { { 0.0f, 0.0f }, { kTrayRadius - 0.01f, 0.0f }, { kTrayRadius, 0.03f },
            { kTrayRadius - 0.02f, 0.03f }, { kTrayRadius - 0.03f, floor }, { 0.0f, floor } }, Vector3(0.62f, 0.62f, 0.64f), 1.0f);

        // Thin clear shells are seen twice per pixel (front and back wall), the liquids are closed volumes
        const Vector3 shell(0.85f, 0.93f, 0.95f);
        const float shellAlpha = 0.16f;
        auto wineGlass = [&](const Vector3 &p, const Vector3 &wine)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.04f, 0.0f }, { 0.04f, 0.006f }, { 0.008f, 0.014f }, { 0.006f, 0.09f },
                { 0.022f, 0.1f }, { 0.043f, 0.13f }, { 0.046f, 0.17f }, { 0.041f, 0.21f } }, shell, shellAlpha);
            addLathe(glass, p, { { 0.0f, 0.103f }, { 0.02f, 0.104f }, { 0.039f, 0.13f }, { 0.042f, 0.155f }, { 0.0f, 0.155f } },
                wine, 0.72f);
        };
        auto tumbler = [&](const Vector3 &p, const Vector3 &drink, Real level, float alpha)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.042f, 0.0f }, { 0.047f, 0.11f } }, shell, shellAlpha);
            addLathe(glass, p, { { 0.0f, 0.006f }, { 0.04f, 0.006f }, { 0.04f + 0.005f * level / 0.11f, level }, { 0.0f, level } },
                drink, alpha);
        };
        auto highball = [&](const Vector3 &p, const Vector3 &drink, float alpha)
        {
            addLathe(glass, p, { { 0.0f, 0.0f }, { 0.032f, 0.0f }, { 0.035f, 0.18f } }, shell, shellAlpha);
            addLathe(glass, p, { { 0.0f, 0.008f }, { 0.03f, 0.008f }, { 0.033f, 0.13f }, { 0.0f, 0.13f } }, drink, alpha);
        };

        const Real ring = 0.25f;
        auto onRing = [&](Real degrees)
        {
            const Real a = degrees * Math::PI / 180.0f;
            return Vector3(ring * std::cos(a), floor, ring * std::sin(a));
        };
        wineGlass(onRing(0.0f), Vector3(0.55f, 0.03f, 0.08f));
        tumbler(onRing(60.0f), Vector3(0.9f, 0.52f, 0.1f), 0.07f, 0.6f);
        highball(onRing(120.0f), Vector3(0.15f, 0.7f, 0.3f), 0.55f);
        wineGlass(onRing(180.0f), Vector3(0.95f, 0.85f, 0.35f));
        tumbler(onRing(240.0f), Vector3(0.6f, 0.25f, 0.06f), 0.05f, 0.75f);
        highball(onRing(300.0f), Vector3(0.2f, 0.4f, 0.95f), 0.5f);

        // Blue glass carafe in the middle, taller than the ring
        addLathe(glass, Vector3(0.0f, floor, 0.0f), { { 0.0f, 0.0f }, { 0.07f, 0.0f }, { 0.075f, 0.16f }, { 0.05f, 0.22f },
            { 0.022f, 0.27f }, { 0.02f, 0.33f }, { 0.026f, 0.34f } }, Vector3(0.3f, 0.5f, 0.95f), 0.3f);
    }

    //--------------------------------------------------------------------------

    Real OITBehaviour::caseGlassOpacity() const
    {
        const Real dist = (mEye - kCaseCenter).length();
        return kCaseGlassAlpha * smoothstep(kCaseFadeNear, kCaseFadeFar, dist);
    }

    //--------------------------------------------------------------------------

    ClearRect OITBehaviour::computeBottlesScreenRect(const Matrix4 &viewProj) const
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
                // Convert NDC (+Y up) to ClearRect top-left pixel coordinates (+Y down)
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

    TResult OITBehaviour::uploadCb(ConstantBuffer *cb, const void *data, size_t bytes)
    {
        Buffer buf = wrapBytes(const_cast<void *>(data), bytes);
        const size_t written = cb->writeData(0, buf, true);
        buf.Data = nullptr;
        return (written == bytes) ? T3D_OK : T3D_ERR_FAIL;
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::packMatrix(float *dst, const Matrix4 &m) const
    {
        // HLSL reads row_major with mul(M, v), GLSL reads column-major with M * v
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

    void OITBehaviour::drawVB(RHIContext *ctx, const VertexBufferPtr &vb, uint32_t stride, uint32_t vertexCount)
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

    void OITBehaviour::render(RHIContext *ctx)
    {
        ctx->setRenderTarget(mTarget.get());
        ctx->setViewport(Viewport {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f});
        ctx->setViewProjectionTransform(mCamera->getViewMatrix(), mCamera->getProjectionMatrix());
        const Matrix4 logicalViewProj = mCamera->getProjectionMatrix() * mCamera->getViewMatrix();

        alignas(16) float data[60];
        packMatrix(data, ctx->getProjViewMatrix());
        float *lightPos = data + 16;
        float *lightColor = data + 16 + kOITLightCount * 4;
        for (uint32_t i = 0; i < kOITLightCount; ++i)
        {
            const bool lamp = (i < 3);
            const Vector3 &p = lamp ? kLampPos[i] : kCaseLightPos;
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

        // Tray turns around the vertical axis through its center
        const Real angle = mElapsed * kTraySpeed;
        const Real c = std::cos(angle), s = std::sin(angle);
        const Matrix4 model(c, 0.0f, s, kTrayCenter.x(),
            0.0f, 1.0f, 0.0f, kTrayCenter.y(),
            -s, 0.0f, c, kTrayCenter.z(),
            0.0f, 0.0f, 0.0f, 1.0f);
        alignas(16) float glassData[20] = {};
        packMatrix(glassData, model);
        glassData[16] = static_cast<float>(mOITCapacity);
        uploadCb(mGlassCB.get(), glassData, sizeof(glassData));

        ctx->clearColor(0, kClearColor);
        ctx->clearDepthStencil(1.0f, 0);
        // Outside the pass: Vulkan cannot clear an image inside a render pass, and the UAV is unbound after reset()
        if (mOIT && mUseUAVClear)
        {
            const uint32_t endValue[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
            ctx->clearUnorderedAccess(mOITHeads->getPixelBuffer(), endValue);
        }
        ctx->beginPass();

        ctx->setRasterizerState(mRasterizer.get());
        ctx->setPrimitiveType(PrimitiveType::kTriangleList);
        ConstantBuffers cbs;
        cbs.push_back(mSceneCB);
        cbs.push_back(mGlassCB);
        ctx->setVSConstantBuffers(0, cbs);
        ctx->setPSConstantBuffers(0, cbs);
        ctx->setVertexShader(mSceneVS.get());
        ctx->setVertexDeclaration(mSceneDecl.get());

        ctx->setDepthStencilState(mOpaqueDepth.get());
        ctx->setBlendState(mOpaqueBlend.get());
        ctx->setPixelShader(mScenePS.get());
        drawVB(ctx, mOpaqueVB, sizeof(SceneVertex), mOpaqueVertexCount);

        // The tray itself is opaque; the glass VS output starts with the scene VS output
        ctx->setVertexShader(mGlassVS.get());
        ctx->setVertexDeclaration(mGlassDecl.get());
        drawVB(ctx, mTrayVB, sizeof(GlassVertex), mTrayVertexCount);

        if (mWboit && mBottleVertexCount > 0)
        {
            // Close the opaque pass so Core RenderTarget::clearColor / clearColorRect run cleanly outside any pass
            ctx->endPass();
            ctx->reset();

            renderBottlesWboit(ctx, logicalViewProj, cbs);

            // Re-enter the main target without clearing color or depth, composite WBOIT bottles, then draw remaining glass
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

        // Glass tests against the bar but leaves the depth alone
        ctx->setDepthStencilState(mGlassDepth.get());
        ctx->setBlendState(mWindowBlend.get());
        ctx->setPixelShader(mWindowPS.get());
        drawVB(ctx, mWindowVB, sizeof(SceneVertex), mWindowVertexCount);

        // The constant is context state, it is set before the blend state that reads it
        const Real opacity = caseGlassOpacity();
        ctx->setBlendConstant(ColorRGBA(opacity, opacity, opacity, opacity));
        ctx->setBlendState(mCaseGlassBlend.get());
        ctx->setPixelShader(mCaseGlassPS.get());
        drawVB(ctx, mCaseGlassVB, sizeof(SceneVertex), mCaseGlassVertexCount);

        renderTrayGlass(ctx);

        ctx->endPass();
        ctx->reset();

        if (mElapsed >= mNextLog)
        {
            mNextLog = mElapsed + 2.0f;
            T3D_LOG_INFO(LOG_TAG_APP, "OIT : t = %.1f s, camera %.2f m from the display case, case glass blend constant %.3f, tray at %.0f degrees",
                mElapsed, (mEye - kCaseCenter).length(), opacity, std::fmod(angle * 180.0f / Math::PI, 360.0f));
        }
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::renderBottlesWboit(RHIContext *ctx, const Matrix4 &viewProj, const ConstantBuffers &cbs)
    {
        // Use Core RenderTarget::clearColor* / clearColorRect outside the render pass to visually demonstrate G-16
        switch (mBottleClearMode)
        {
        case BottleClearMode::kNormalMRT:
            {
                // RT0 (accum, RGBA16F) cleared with alpha == 0.0f; RT1 (reveal, RGBA8) cleared to 1.0f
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
                // Simulates legacy clearColor with alpha hardcoded to 1.0f -> denominator gets +1 and bottles turn dark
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
                // Simulates legacy single-color clear(0,0,0,0) across all attachments -> revealage=0 blacks out the bar
                mWboitTarget->clearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
            }
            break;

        case BottleClearMode::kClearRectWindow:
            {
                // Pre-fill MRT with a soft purple haze, then clear only the live projected bottle rect to clean WBOIT values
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

    void OITBehaviour::renderTrayGlass(RHIContext *ctx)
    {
        ctx->setVertexShader(mGlassVS.get());
        ctx->setVertexDeclaration(mGlassDecl.get());
        ctx->setDepthStencilState(mGlassDepth.get());

        if (!mOIT)
        {
            ctx->setBlendState(mAlphaBlend.get());
            ctx->setPixelShader(mGlassFallbackPS.get());
            drawVB(ctx, mGlassVB, sizeof(GlassVertex), mGlassVertexCount);
            return;
        }

        if (!mSlotCheckDone)
        {
            // u0 is the color target of mTarget, a pixel shader UAV there has to be refused
            mSlotCheckDone = true;
            UnorderedAccessBuffers conflicting;
            conflicting.push_back(mOITHeads->getPixelBuffer());
            const TResult ret = ctx->setPSUnorderedAccessBuffers(0, conflicting);
            T3D_LOG_INFO(LOG_TAG_APP, "OIT : binding a pixel shader UAV at u0 next to one color target %s (ERROR [%d]).",
                ret == T3D_ERR_INVALID_PARAM ? "is rejected as expected" : "was NOT rejected", ret);
        }

        // The counter restarts at 0 every frame, the head pointers keep their binding counter
        UnorderedAccessBuffers uavs;
        uavs.push_back(mOITHeads->getPixelBuffer());
        uavs.push_back(mOITNodes);
        UAVInitialCounts counts;
        counts.push_back(kKeepUAVCounter);
        counts.push_back(0);
        ctx->setPSUnorderedAccessBuffers(kOITHeadSlot, uavs, counts);

        // Pass 1 when the backend cannot clear a UAV: every head pointer to the list terminator
        if (!mUseUAVClear)
        {
            ctx->setVertexShader(mFullscreenVS.get());
            ctx->setVertexDeclaration(mFullscreenDecl.get());
            ctx->setDepthStencilState(mNoDepth.get());
            ctx->setBlendState(mNoColorBlend.get());
            ctx->setPixelShader(mOITClearPS.get());
            drawVB(ctx, mFullscreenVB, sizeof(SceneVertex), 3);
            ctx->uavBarrier(UnorderedAccessBuffers());
        }

        // Pass 2: glass fragments that survive the depth test go onto their pixel's list
        ctx->setVertexShader(mGlassVS.get());
        ctx->setVertexDeclaration(mGlassDecl.get());
        ctx->setDepthStencilState(mGlassDepth.get());
        ctx->setPixelShader(mOITBuildPS.get());
        drawVB(ctx, mGlassVB, sizeof(GlassVertex), mGlassVertexCount);
        ctx->uavBarrier(UnorderedAccessBuffers());

        // Pass 3: sort and composite over the scene
        ctx->setVertexShader(mFullscreenVS.get());
        ctx->setVertexDeclaration(mFullscreenDecl.get());
        ctx->setDepthStencilState(mNoDepth.get());
        ctx->setBlendState(mResolveBlend.get());
        ctx->setPixelShader(mOITResolvePS.get());
        drawVB(ctx, mFullscreenVB, sizeof(SceneVertex), 3);
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onPostRender(RHIContext *ctx)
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
