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

#include "ResizeWindowApp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace Tiny3D;

ResizeWindowApp theApp;

namespace
{
    struct PosUVColorVertex
    {
        float pos[3];
        float uv[2];
        float color[4];
    };

    constexpr struct
    {
        uint32_t width;
        uint32_t height;
    } kOffscreenPresets[] = {
        { 160u, 120u },
        { 641u, 359u },
        { 320u, 240u },
        { 800u, 600u },
    };
    constexpr uint32_t kPresetCount = static_cast<uint32_t>(sizeof(kOffscreenPresets) / sizeof(kOffscreenPresets[0]));

    Buffer makeOwnedBuffer(const void *src, size_t bytes)
    {
        Buffer buf;
        buf.DataSize = bytes;
        buf.Data = T3D_POD_NEW_ARRAY(uint8_t, bytes);
        if (buf.Data != nullptr && src != nullptr && bytes > 0)
        {
            std::memcpy(buf.Data, src, bytes);
        }
        return buf;
    }

    TextureSubresource makeSub(uint32_t mipLevel, uint32_t mipCount, uint32_t firstSlice, uint32_t sliceCount)
    {
        TextureSubresource sub;
        sub.mipLevel = mipLevel;
        sub.mipCount = mipCount;
        sub.firstSlice = firstSlice;
        sub.sliceCount = sliceCount;
        return sub;
    }

    VertexBufferPtr makeQuadVB(float x0, float y0, float x1, float y1, float z,
        float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f)
    {
        const PosUVColorVertex verts[6] = {
            { { x0, y1, z }, { 0.0f, 0.0f }, { r, g, b, a } },
            { { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } },
            { { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } },
            { { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } },
            { { x1, y0, z }, { 1.0f, 1.0f }, { r, g, b, a } },
            { { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } },
        };
        return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 6,
            makeOwnedBuffer(verts, sizeof(verts)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    VertexDeclarationPtr createPosUVColorDecl(ShaderVariant *vs)
    {
        VertexAttributes attrs;
        attrs.emplace_back(0u, 0u,
            VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0u);
        attrs.emplace_back(0u, static_cast<uint32_t>(sizeof(float) * 3),
            VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0u);
        attrs.emplace_back(0u, static_cast<uint32_t>(sizeof(float) * 5),
            VertexAttribute::Type::E_VAT_FLOAT4, VertexAttribute::Semantic::E_VAS_DIFFUSE, 0u);
        return T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vs);
    }

    void bindVB(RHIContext *ctx, VertexBuffer *vb)
    {
        VertexBuffers vbs { vb };
        VertexStrides strides { sizeof(PosUVColorVertex) };
        VertexOffsets offsets { 0u };
        ctx->setVertexBuffers(0, vbs, strides, offsets);
    }
}

//------------------------------------------------------------------------------

ResizeWindowApp::ResizeWindowApp()
{
}

ResizeWindowApp::~ResizeWindowApp()
{
}

//------------------------------------------------------------------------------

TResult ResizeWindowApp::go(int32_t argc, char *argv[])
{
    Tiny3D::Agent *theEngine = T3D_NEW Tiny3D::Agent();

    // 以 autoCreateWindow = false 初始化：先照常读取各平台 Tiny3D.cfg 并加载默认后端，
    // 再于 applicationDidFinishLaunching 内开启 resizable = true 创建跨平台可拖拽窗口。
    TResult ret = theEngine->init(argc, argv, false, true);
    if (ret == T3D_OK)
    {
        theEngine->run();
    }

    T3D_SAFE_DELETE(theEngine);
    return ret;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::parseArgs(int32_t argc, char *argv[])
{
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const String arg(argv[i]);
        if (arg.rfind("--frames=", 0) == 0)
        {
            mMaxFrames = static_cast<uint32_t>(std::strtoul(arg.substr(9).c_str(), nullptr, 10));
        }
        else if (arg == "--no-auto")
        {
            mAutoResize = false;
        }
        else if (arg.rfind("--offscreen=", 0) == 0)
        {
            uint32_t w = 0, h = 0;
            if (std::sscanf(arg.substr(12).c_str(), "%ux%u", &w, &h) == 2 && w > 0 && h > 0)
            {
                mCurrentOffW = w;
                mCurrentOffH = h;
                mPendingOffW = w;
                mPendingOffH = h;
                mAutoResize = false;
            }
        }
    }
}

//------------------------------------------------------------------------------

TResult ResizeWindowApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    parseArgs(argc, argv);

    // 通过引擎标准跨平台 Settings 开启窗口可自由缩放（无需平台私有 API）
    Settings &settings = T3D_AGENT.getSettings();
    settings.renderSettings.resizable = true;
    settings.renderSettings.title = TINY3D_SAMPLE_NAME;

    RenderWindowPtr rw;
    TResult ret = T3D_AGENT.createDefaultRenderWindow(rw, true);
    if (T3D_FAILED(ret) || rw == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create resizable default render window (%d) !", ret);
        return T3D_FAILED(ret) ? ret : T3D_ERR_FAIL;
    }
    T3D_AGENT.addRenderWindow(rw);

    mWindowRT = RenderTarget::create(rw);
    if (mWindowRT == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create window RenderTarget !");
        return T3D_ERR_FAIL;
    }

    if (!initResources())
    {
        releaseResources();
        return T3D_ERR_FAIL;
    }

    mStartTime = std::chrono::steady_clock::now();
    mLastAutoToggleTime = mStartTime;
    mLastTitleUpdateTime = mStartTime;
    mReady = true;

    const RenderWindowDesc &desc = rw->getDescriptor();
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rendererName = (renderer != nullptr) ? renderer->getName().c_str() : "Unknown";

    T3D_LOG_INFO(LOG_TAG_APP,
        "========================================================================");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  Tiny3D ResizeWindowApp [%s] (Logical=%ux%u, MSAA=%ux, Offscreen=%ux%u)",
        rendererName, desc.Width, desc.Height, desc.MSAA.Count, mCurrentOffW, mCurrentOffH);
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Left Half  : Offscreen 1x RT dynamically resizing (160x120 <-> 641x359)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Right Half : Window MSAA Cross-Pass Load & Persistent Depth Occlusion");
    T3D_LOG_INFO(LOG_TAG_APP,
        "                 (Cyan ribbon passes BEHIND gold diamond & IN FRONT of star!)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - BottomRight: Logical-pixel Scissor verification strip (HiDPI / Retina)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  Controls: Drag Window Edges | [R] Toggle 160x120<->641x359 | [C] Cycle Presets | [P] Pause Auto | [M] Scissor | [ESC] Quit");
    T3D_LOG_INFO(LOG_TAG_APP,
        "========================================================================");

    updateWindowTitle();
    return T3D_OK;
}

//------------------------------------------------------------------------------

bool ResizeWindowApp::initResources()
{
    if (!createResizeWindowShaders(mShaders))
    {
        return false;
    }

    mSolidDecl = createPosUVColorDecl(mShaders.solidVS.get());
    mSpinDecl = createPosUVColorDecl(mShaders.spinVS.get());
    if (mSolidDecl == nullptr || mSpinDecl == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create VertexDeclarations !");
        return false;
    }

    BlendDesc bd {};
    bd.RenderTargetStates[0].BlendEnable = false;
    bd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
    mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);

    RasterizerDesc rd {};
    rd.CullMode = CullingMode::kNone;
    rd.ScissorEnable = false;
    mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

    RasterizerDesc rds {};
    rds.CullMode = CullingMode::kNone;
    rds.ScissorEnable = true;
    mRasterScissor = T3D_RENDER_STATE_MGR.loadRasterizerState(rds);

    DepthStencilDesc dsOff {};
    dsOff.DepthTestEnable = false;
    dsOff.DepthWriteEnable = false;
    mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOff);

    DepthStencilDesc dsOn {};
    dsOn.DepthTestEnable = true;
    dsOn.DepthWriteEnable = true;
    dsOn.DepthFunc = CompareFunction::kLessEqual;
    mDepthLessEq = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsOn);

    SamplerDesc sd {};
    sd.MinFilter = FilterOptions::kPoint;
    sd.MagFilter = FilterOptions::kPoint;
    sd.MipFilter = FilterOptions::kPoint;
    sd.AddressU = TextureAddressMode::kClamp;
    sd.AddressV = TextureAddressMode::kClamp;
    sd.AddressW = TextureAddressMode::kClamp;
    mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sd);

    if (mBlend == nullptr || mRaster == nullptr || mRasterScissor == nullptr
        || mDepthOff == nullptr || mDepthLessEq == nullptr || mPointSampler == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create render states !");
        return false;
    }

    const DemoCB zeroCB {};
    for (uint32_t i = 0; i < 8; ++i)
    {
        char debugName[32];
        snprintf(debugName, sizeof(debugName), "ResizeDemoCB_%u", i);
        // GL4 / GLES3 按 ConstantBuffer::getName() 与 GLSL uniform block 名匹配绑定，
        // 必须与着色器内的 `ResizeDemoCB` 一致；loadConstantBuffer 每次生成独立 UUID 不会复用。
        mCBs[i] = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
            "ResizeDemoCB", 0,
            makeOwnedBuffer(&zeroCB, sizeof(zeroCB)),
            MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
        if (mCBs[i] == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create ConstantBuffer %u !", i);
            return false;
        }
        mCBs[i]->setDebugName(debugName);
    }

    // 布局几何：左半屏采样面板、右半屏面板、中线、全屏 Scissor 覆盖矩形
    mLeftPanelVB = makeQuadVB(-0.96f, -0.88f, -0.02f, 0.88f, 0.90f);
    mRightPanelVB = makeQuadVB(0.02f, -0.88f, 0.96f, 0.88f, 0.95f);
    mDividerVB = makeQuadVB(-0.006f, -1.0f, 0.006f, 1.0f, 0.05f);
    mScissorOverlayVB = makeQuadVB(-1.0f, -1.0f, 1.0f, 1.0f, 0.02f);

    // 远端旋转五叶星（z = 0.55）
    std::vector<PosUVColorVertex> starVerts;
    const int blades = 5;
    const float colors[5][3] = {
        { 1.00f, 0.35f, 0.30f },
        { 0.98f, 0.78f, 0.22f },
        { 0.25f, 0.88f, 0.55f },
        { 0.25f, 0.72f, 0.98f },
        { 0.82f, 0.40f, 0.98f },
    };
    for (int i = 0; i < blades; ++i)
    {
        const float a0 = static_cast<float>(i) * (6.2831853f / static_cast<float>(blades));
        const float a1 = a0 + 0.34f;
        const float rOuter = 0.64f;
        const float rInner = 0.16f;
        PosUVColorVertex v0 { { 0.0f, 0.0f, 0.55f }, { 0.5f, 0.5f },
            { colors[i][0], colors[i][1], colors[i][2], 1.0f } };
        PosUVColorVertex v1 { { std::cos(a0) * rOuter, std::sin(a0) * rOuter, 0.55f }, { 1.0f, 0.0f },
            { colors[i][0], colors[i][1], colors[i][2], 1.0f } };
        PosUVColorVertex v2 { { std::cos(a1) * rInner, std::sin(a1) * rInner, 0.55f }, { 0.0f, 1.0f },
            { 1.0f, 1.0f, 1.0f, 1.0f } };
        starVerts.push_back(v0);
        starVerts.push_back(v1);
        starVerts.push_back(v2);
    }
    mStarVertCount = static_cast<uint32_t>(starVerts.size());
    mStarVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
        sizeof(PosUVColorVertex), mStarVertCount,
        makeOwnedBuffer(starVerts.data(), starVerts.size() * sizeof(PosUVColorVertex)),
        MemoryType::kVRAM, Usage::kStatic, kCPUNone);

    // 近端旋转金色菱形盾牌（z = 0.25）
    const PosUVColorVertex shield[6] = {
        { {  0.00f,  0.34f, 0.25f }, { 0.5f, 0.0f }, { 1.00f, 0.85f, 0.20f, 1.0f } },
        { {  0.26f,  0.00f, 0.25f }, { 1.0f, 0.5f }, { 0.95f, 0.60f, 0.10f, 1.0f } },
        { {  0.00f, -0.34f, 0.25f }, { 0.5f, 1.0f }, { 1.00f, 0.85f, 0.20f, 1.0f } },
        { {  0.00f,  0.34f, 0.25f }, { 0.5f, 0.0f }, { 1.00f, 0.85f, 0.20f, 1.0f } },
        { {  0.00f, -0.34f, 0.25f }, { 0.5f, 1.0f }, { 1.00f, 0.85f, 0.20f, 1.0f } },
        { { -0.26f,  0.00f, 0.25f }, { 0.0f, 0.5f }, { 0.95f, 0.60f, 0.10f, 1.0f } },
    };
    mShieldVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
        sizeof(PosUVColorVertex), 6,
        makeOwnedBuffer(shield, sizeof(shield)),
        MemoryType::kVRAM, Usage::kStatic, kCPUNone);

    // 中间深度穿梭青色光带（z = 0.40，处于近盾牌 0.25 与远五叶星 0.55 之间）
    mRibbonVB = makeQuadVB(-0.58f, -0.07f, 0.58f, 0.07f, 0.40f, 0.10f, 0.95f, 0.98f, 1.0f);

    if (mLeftPanelVB == nullptr || mRightPanelVB == nullptr || mDividerVB == nullptr
        || mScissorOverlayVB == nullptr || mStarVB == nullptr || mShieldVB == nullptr || mRibbonVB == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create VertexBuffers !");
        return false;
    }

    // 离屏 1x 颜色+深度 RenderTarget（用于实时动态 resizeRenderTarget）
    mOffColor = T3D_TEXTURE_MGR.createRenderTexture(
        "ResizeWindowApp_OffscreenColor", mCurrentOffW, mCurrentOffH,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, true);
    mOffDepth = T3D_TEXTURE_MGR.createRenderTexture(
        "ResizeWindowApp_OffscreenDepth", mCurrentOffW, mCurrentOffH,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false);
    if (mOffColor == nullptr || mOffDepth == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create offscreen RenderTextures !");
        return false;
    }
    mOffRT = RenderTarget::create(mOffColor.get(), mOffDepth.get());
    if (mOffRT == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ResizeWindowApp: failed to create offscreen RenderTarget !");
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::releaseResources()
{
    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx != nullptr)
    {
        ctx->resetRenderTarget();
    }

    mOffRT = nullptr;
    if (mOffDepth != nullptr)
    {
        T3D_TEXTURE_MGR.unload(mOffDepth);
        mOffDepth = nullptr;
    }
    if (mOffColor != nullptr)
    {
        T3D_TEXTURE_MGR.unload(mOffColor);
        mOffColor = nullptr;
    }

    mRibbonVB = nullptr;
    mShieldVB = nullptr;
    mStarVB = nullptr;
    mScissorOverlayVB = nullptr;
    mDividerVB = nullptr;
    mRightPanelVB = nullptr;
    mLeftPanelVB = nullptr;

    for (uint32_t i = 0; i < 8; ++i)
    {
        mCBs[i] = nullptr;
    }

    mPointSampler = nullptr;
    mDepthLessEq = nullptr;
    mDepthOff = nullptr;
    mRasterScissor = nullptr;
    mRaster = nullptr;
    mBlend = nullptr;
    mSpinDecl = nullptr;
    mSolidDecl = nullptr;
    mShaders = {};
    mWindowRT = nullptr;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::applyOffscreenResize(RHIContext *ctx, uint32_t width, uint32_t height)
{
    if (ctx == nullptr || mOffRT == nullptr || width == 0u || height == 0u)
    {
        return;
    }
    if (width == mCurrentOffW && height == mCurrentOffH)
    {
        return;
    }

    // 统一通过 RHIContext::resizeRenderTarget 执行整组附件（颜色+深度）动态缩放
    const TResult ret = ctx->resizeRenderTarget(mOffRT.get(), width, height);
    if (T3D_SUCCEEDED(ret))
    {
        mCurrentOffW = width;
        mCurrentOffH = height;
        ++mResizeCount;
        mTitleDirty = true;
        T3D_LOG_INFO(LOG_TAG_APP,
            "ResizeWindowApp: offscreen RT resized -> %ux%u (total resizes=%llu)",
            mCurrentOffW, mCurrentOffH, static_cast<unsigned long long>(mResizeCount));
    }
    else
    {
        T3D_LOG_ERROR(LOG_TAG_APP,
            "ResizeWindowApp: resizeRenderTarget(%ux%u) failed with error %d !", width, height, ret);
    }
}

//------------------------------------------------------------------------------

bool ResizeWindowApp::pollEvents()
{
    bool running = Tiny3D::WindowApplication::pollEvents();
    if (!running)
    {
        return false;
    }

    if (mMaxFrames > 0u && mRenderedFrames >= mMaxFrames)
    {
        return false;
    }

    if (Input::getInstancePtr() != nullptr)
    {
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_ESCAPE))
        {
            return false;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_R))
        {
            mAutoResize = false;
            mPresetIndex = (mCurrentOffW == 160u && mCurrentOffH == 120u) ? 1u : 0u;
            mPendingOffW = kOffscreenPresets[mPresetIndex].width;
            mPendingOffH = kOffscreenPresets[mPresetIndex].height;
            mHasPendingOffResize = true;
            mTitleDirty = true;
        }
        else if (T3D_INPUT.getKeyDown(APP_SCANCODE_C))
        {
            mAutoResize = false;
            mPresetIndex = (mPresetIndex + 1u) % kPresetCount;
            mPendingOffW = kOffscreenPresets[mPresetIndex].width;
            mPendingOffH = kOffscreenPresets[mPresetIndex].height;
            mHasPendingOffResize = true;
            mTitleDirty = true;
        }
        else if (T3D_INPUT.getKeyDown(APP_SCANCODE_P))
        {
            mAutoResize = !mAutoResize;
            mLastAutoToggleTime = std::chrono::steady_clock::now();
            mTitleDirty = true;
        }
        else if (T3D_INPUT.getKeyDown(APP_SCANCODE_M))
        {
            mShowScissorBox = !mShowScissorBox;
            mTitleDirty = true;
        }
    }

    return true;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::onPreRender()
{
    if (!mReady)
    {
        return;
    }

    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx == nullptr)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();

    if (mMaxFrames > 0u)
    {
        if (mAutoResize && mRenderedFrames == (mMaxFrames / 2u) && mCurrentOffW == 160u)
        {
            mPresetIndex = 1u;
            mPendingOffW = kOffscreenPresets[1].width;
            mPendingOffH = kOffscreenPresets[1].height;
            mHasPendingOffResize = true;
        }
    }
    else if (mAutoResize && std::chrono::duration<double>(now - mLastAutoToggleTime).count() >= 2.5)
    {
        mLastAutoToggleTime = now;
        mPresetIndex = (mPresetIndex == 0u) ? 1u : 0u;
        mPendingOffW = kOffscreenPresets[mPresetIndex].width;
        mPendingOffH = kOffscreenPresets[mPresetIndex].height;
        mHasPendingOffResize = true;
    }

    if (mHasPendingOffResize)
    {
        mHasPendingOffResize = false;
        applyOffscreenResize(ctx, mPendingOffW, mPendingOffH);
    }
}

//------------------------------------------------------------------------------

void ResizeWindowApp::onRender()
{
    if (!mReady || mWindowRT == nullptr || mOffRT == nullptr)
    {
        return;
    }

    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx == nullptr)
    {
        return;
    }

    RenderWindow *rw = mWindowRT->getRenderWindow().get();
    if (rw == nullptr)
    {
        return;
    }

    const uint32_t winW = rw->getDescriptor().Width;
    const uint32_t winH = rw->getDescriptor().Height;
    if (winW == 0u || winH == 0u)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const float t = (mMaxFrames > 0u)
        ? (0.55f + static_cast<float>(mRenderedFrames) * 0.04f)
        : std::chrono::duration<float>(now - mStartTime).count();

    const float halfAspect = (winH > 0u)
        ? (static_cast<float>(winW) * 0.5f / static_cast<float>(winH)) : 1.0f;
    const float offAspect = (mCurrentOffH > 0u)
        ? (static_cast<float>(mCurrentOffW) / static_cast<float>(mCurrentOffH)) : 1.0f;

    auto writeCB = [&](uint32_t idx, float r, float g, float b, float a,
        float angle = 0.0f, float aspect = 1.0f, float ox = 0.0f, float oy = 0.0f) {
        DemoCB cb { { r, g, b, a }, { angle, aspect, ox, oy } };
        Buffer view;
        view.Data = reinterpret_cast<uint8_t *>(&cb);
        view.DataSize = sizeof(cb);
        ctx->writeBuffer(mCBs[idx].get(), view, true, 0u);
    };

    const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };

    // =========================================================================
    // Pass 1（主窗口）：清屏 + 清深度，绘制右半屏底板、远端五叶星(z=0.55)与近端金色菱形(z=0.25)
    // =========================================================================
    if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get())))
    {
        return;
    }
    ctx->setViewport(fullVP);
    ctx->clearColor(ColorRGBA(0.08f, 0.10f, 0.16f, 1.0f));
    ctx->clearDepthStencil(1.0f, 0u);
    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
    ctx->setBlendState(mBlend.get());
    ctx->setRasterizerState(mRaster.get());

    // 1.1 右半屏深蓝框背景（不写深度）
    ctx->setDepthStencilState(mDepthOff.get());
    ctx->setVertexDeclaration(mSolidDecl.get());
    ctx->setVertexShader(mShaders.solidVS.get());
    ctx->setPixelShader(mShaders.solidPS.get());

    writeCB(0, 0.11f, 0.15f, 0.24f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[0] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mRightPanelVB.get());
    ctx->render(6, 0);

    // 1.2 右半屏 Pass 1：开启深度测试与写入，绘制五叶星(z=0.55) + 金色盾牌(z=0.25)
    ctx->setDepthStencilState(mDepthLessEq.get());
    ctx->setVertexDeclaration(mSpinDecl.get());
    ctx->setVertexShader(mShaders.spinVS.get());
    ctx->setPixelShader(mShaders.solidPS.get());

    writeCB(1, 1.0f, 1.0f, 1.0f, 1.0f, t * 0.90f, halfAspect * 1.9f, 0.49f, 0.0f);
    {
        ConstantBuffers cbs { mCBs[1] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mStarVB.get());
    ctx->render(mStarVertCount, 0);

    writeCB(2, 1.0f, 1.0f, 1.0f, 1.0f, -t * 0.45f, halfAspect * 1.9f, 0.49f, 0.0f);
    {
        ConstantBuffers cbs { mCBs[2] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mShieldVB.get());
    ctx->render(6, 0);

    // =========================================================================
    // 中间插播 Pass（动态缩放离屏 1x RT）：强制切离主窗口 RenderTarget，
    // 在实时缩放的 mOffRT 上渲染同一旋转几何，低分（紫红底）与高分（深绿底）一目了然
    // =========================================================================
    if (T3D_SUCCEEDED(ctx->setRenderTarget(mOffRT.get())))
    {
        ctx->setViewport(fullVP);
        if (mCurrentOffW >= 400u)
        {
            ctx->clearColor(ColorRGBA(0.06f, 0.22f, 0.20f, 1.0f));
        }
        else
        {
            ctx->clearColor(ColorRGBA(0.24f, 0.09f, 0.16f, 1.0f));
        }
        ctx->clearDepthStencil(1.0f, 0u);
        ctx->setBlendState(mBlend.get());
        ctx->setRasterizerState(mRaster.get());
        ctx->setDepthStencilState(mDepthLessEq.get());
        ctx->setVertexDeclaration(mSpinDecl.get());
        ctx->setVertexShader(mShaders.spinVS.get());
        ctx->setPixelShader(mShaders.solidPS.get());

        writeCB(3, 1.0f, 1.0f, 1.0f, 1.0f, t * 0.90f, offAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[3] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mStarVB.get());
        ctx->render(mStarVertCount, 0);

        writeCB(4, 1.0f, 1.0f, 1.0f, 1.0f, -t * 0.45f, offAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[4] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mShieldVB.get());
        ctx->render(6, 0);
    }

    // =========================================================================
    // Pass 2（重入主窗口，不 Clear！）：
    // 1. 右半屏以 Load 恢复 Pass 1 的窗口 MSAA 颜色与持久深度，绘制中间深度(z=0.40)青色光带
    // 2. 左半屏采样刚刚动态缩放后的离屏颜色纹理
    // 3. 中央分割线 + 右下角逻辑像素 Scissor 验证条（HiDPI / Retina 换算验证）
    // =========================================================================
    if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get())))
    {
        return;
    }
    ctx->setViewport(fullVP);

    // 2.1 右半屏跨 Pass MSAA Load + 持久深度测试绘制青色光带（z = 0.40）
    ctx->setDepthStencilState(mDepthLessEq.get());
    ctx->setRasterizerState(mRaster.get());
    ctx->setVertexDeclaration(mSpinDecl.get());
    ctx->setVertexShader(mShaders.spinVS.get());
    ctx->setPixelShader(mShaders.solidPS.get());

    writeCB(5, 1.0f, 1.0f, 1.0f, 1.0f, t * 1.40f + 0.5f, halfAspect * 1.9f, 0.49f, 0.0f);
    {
        ConstantBuffers cbs { mCBs[5] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mRibbonVB.get());
    ctx->render(6, 0);

    // 2.2 左半屏采样动态缩放后的离屏颜色纹理
    ctx->setDepthStencilState(mDepthOff.get());
    ctx->setVertexDeclaration(mSolidDecl.get());
    ctx->setVertexShader(mShaders.solidVS.get());
    ctx->setPixelShader(mShaders.sample2DPS.get());

    writeCB(6, 1.0f, 1.0f, 1.0f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[6] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    {
        PixelBuffers pbs { mOffColor->getPixelBuffer() };
        TextureSubresources subs { makeSub(0u, 1u, 0u, 1u) };
        ctx->setPSPixelBuffers(0, pbs, subs);
        Samplers samps { mPointSampler };
        ctx->setPSSamplers(0, samps);
    }
    bindVB(ctx, mLeftPanelVB.get());
    ctx->render(6, 0);
    {
        PixelBuffers unbind { nullptr };
        ctx->setPSPixelBuffers(0, unbind);
    }

    // 2.3 中央分隔线
    ctx->setPixelShader(mShaders.solidPS.get());
    writeCB(7, 0.90f, 0.93f, 1.0f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[7] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mDividerVB.get());
    ctx->render(6, 0);

    // 2.4 右下角逻辑像素 Scissor 验证条（HiDPI / Retina 下须精准贴齐物理右下角）
    if (mShowScissorBox && winW > 140u && winH > 60u)
    {
        ctx->setScissorRect(winW - 120u, winH - 36u, 108u, 24u);
        ctx->setRasterizerState(mRasterScissor.get());
        writeCB(0, 0.98f, 0.42f, 0.18f, 1.0f);
        {
            ConstantBuffers cbs { mCBs[0] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mScissorOverlayVB.get());
        ctx->render(6, 0);
        ctx->setRasterizerState(mRaster.get());
    }

    ++mRenderedFrames;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::onPostRender()
{
    if (!mReady)
    {
        return;
    }

    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (rw == nullptr)
    {
        return;
    }

    const uint32_t winW = rw->getDescriptor().Width;
    const uint32_t winH = rw->getDescriptor().Height;
    const auto now = std::chrono::steady_clock::now();
    const double sinceLastTitle = std::chrono::duration<double>(now - mLastTitleUpdateTime).count();

    if (mTitleDirty || winW != mLastTitleWinW || winH != mLastTitleWinH
        || mResizeCount != mLastTitleResizeCount || sinceLastTitle >= 0.4)
    {
        mLastTitleUpdateTime = now;
        updateWindowTitle();
    }
}

//------------------------------------------------------------------------------

void ResizeWindowApp::updateWindowTitle()
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (rw == nullptr)
    {
        return;
    }

    const RenderWindowDesc &desc = rw->getDescriptor();
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rendererName = (renderer != nullptr) ? renderer->getName().c_str() : "RHI";
    const double fps = T3D_AGENT.getCurrentFPS();

    char titleBuf[512];
    snprintf(titleBuf, sizeof(titleBuf),
        "%s [%s] | Win:%ux%u MSAA:%ux | OffscreenRT:%ux%u (%s, #%llu) | Scissor:%s | FPS:%.1f | [R/C/P/M/ESC]",
        TINY3D_SAMPLE_NAME,
        rendererName,
        desc.Width, desc.Height, desc.MSAA.Count,
        mCurrentOffW, mCurrentOffH,
        mAutoResize ? "Auto" : "Manual",
        static_cast<unsigned long long>(mResizeCount),
        mShowScissorBox ? "ON" : "OFF",
        fps);
    rw->setTitle(titleBuf);

    mLastTitleWinW = desc.Width;
    mLastTitleWinH = desc.Height;
    mLastTitleResizeCount = mResizeCount;
    mTitleDirty = false;
}

//------------------------------------------------------------------------------

void ResizeWindowApp::applicationWillTerminate()
{
    mReady = false;
    releaseResources();
}
