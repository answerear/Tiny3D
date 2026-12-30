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

#include "ReadbackApp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace Tiny3D;

ReadbackApp theApp;

namespace
{
    struct PosUVColorVertex
    {
        float pos[3];
        float uv[2];
        float color[4];
    };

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

    Buffer makeSentinelBuffer()
    {
        const uint8_t pat[16] = {
            0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE, 0xBA, 0xBE,
            0x55, 0xAA, 0x11, 0x22, 0x33, 0x44, 0x77, 0x88
        };
        return makeOwnedBuffer(pat, sizeof(pat));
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
        float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f, bool flipV = false)
    {
        const float vTop = flipV ? 1.0f : 0.0f;
        const float vBot = flipV ? 0.0f : 1.0f;
        const PosUVColorVertex verts[6] = {
            { { x0, y1, z }, { 0.0f, vTop }, { r, g, b, a } },
            { { x1, y1, z }, { 1.0f, vTop }, { r, g, b, a } },
            { { x0, y0, z }, { 0.0f, vBot }, { r, g, b, a } },
            { { x1, y1, z }, { 1.0f, vTop }, { r, g, b, a } },
            { { x1, y0, z }, { 1.0f, vBot }, { r, g, b, a } },
            { { x0, y0, z }, { 0.0f, vBot }, { r, g, b, a } },
        };
        return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 6,
            makeOwnedBuffer(verts, sizeof(verts)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    void flipRowsRGBA(std::vector<uint8_t> &img, uint32_t w, uint32_t h)
    {
        const size_t rowBytes = static_cast<size_t>(w) * 4u;
        if (h < 2u || rowBytes == 0u || img.size() < rowBytes * h)
        {
            return;
        }
        std::vector<uint8_t> tmp(rowBytes);
        for (uint32_t y = 0; y < h / 2u; ++y)
        {
            uint8_t *top = &img[static_cast<size_t>(y) * rowBytes];
            uint8_t *bot = &img[static_cast<size_t>(h - 1u - y) * rowBytes];
            std::memcpy(tmp.data(), top, rowBytes);
            std::memcpy(top, bot, rowBytes);
            std::memcpy(bot, tmp.data(), rowBytes);
        }
    }

    VertexDeclarationPtr createPosUVColorDecl(ShaderVariant *vs)
    {
        VertexAttributes attrs;
        attrs.emplace_back(0, 0,
            VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
        attrs.emplace_back(0, static_cast<uint32_t>(sizeof(float) * 3),
            VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
        attrs.emplace_back(0, static_cast<uint32_t>(sizeof(float) * 5),
            VertexAttribute::Type::E_VAT_FLOAT4, VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
        return T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, vs);
    }

    void bindVB(RHIContext *ctx, VertexBuffer *vb)
    {
        VertexBuffers vbs { vb };
        VertexStrides strides { sizeof(PosUVColorVertex) };
        VertexOffsets offsets { 0u };
        ctx->setVertexBuffers(0, vbs, strides, offsets);
    }

    std::vector<uint8_t> buildPattern(size_t count, uint8_t seed)
    {
        std::vector<uint8_t> out(count);
        for (size_t i = 0; i < count; ++i)
        {
            out[i] = static_cast<uint8_t>((i * 29u + seed * 53u + 17u) & 0xFFu);
        }
        return out;
    }

    bool colorNear(const uint8_t *rgba, uint8_t r, uint8_t g, uint8_t b, int tol = 10)
    {
        return std::abs(static_cast<int>(rgba[0]) - static_cast<int>(r)) <= tol
            && std::abs(static_cast<int>(rgba[1]) - static_cast<int>(g)) <= tol
            && std::abs(static_cast<int>(rgba[2]) - static_cast<int>(b)) <= tol;
    }

    void drawBorderRGBA(std::vector<uint8_t> &img, uint32_t w, uint32_t h,
        uint32_t thickness, uint8_t r, uint8_t g, uint8_t b)
    {
        if (img.size() < static_cast<size_t>(w) * h * 4u)
        {
            return;
        }
        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                if (x < thickness || x + thickness >= w || y < thickness || y + thickness >= h)
                {
                    uint8_t *p = &img[(static_cast<size_t>(y) * w + x) * 4u];
                    p[0] = r;
                    p[1] = g;
                    p[2] = b;
                    p[3] = 255u;
                }
            }
        }
    }

    void drawCrosshairRGBA(std::vector<uint8_t> &img, uint32_t w, uint32_t h,
        uint32_t cx, uint32_t cy, uint32_t arm, uint8_t r, uint8_t g, uint8_t b)
    {
        if (img.size() < static_cast<size_t>(w) * h * 4u)
        {
            return;
        }
        auto put = [&](uint32_t x, uint32_t y) {
            if (x < w && y < h)
            {
                uint8_t *p = &img[(static_cast<size_t>(y) * w + x) * 4u];
                p[0] = r;
                p[1] = g;
                p[2] = b;
                p[3] = 255u;
            }
        };
        for (uint32_t d = 0; d <= arm; ++d)
        {
            if (cx >= d) put(cx - d, cy);
            put(cx + d, cy);
            if (cy >= d) put(cx, cy - d);
            put(cx, cy + d);
        }
    }

    void drawStatusDotRGBA(std::vector<uint8_t> &img, uint32_t w, uint32_t h,
        uint32_t cx, uint32_t cy, uint32_t radius, bool pass)
    {
        const uint8_t r = pass ? 45u : 245u;
        const uint8_t g = pass ? 235u : 45u;
        const uint8_t b = pass ? 105u : 45u;
        const int r2 = static_cast<int>(radius * radius);
        for (int dy = -static_cast<int>(radius); dy <= static_cast<int>(radius); ++dy)
        {
            for (int dx = -static_cast<int>(radius); dx <= static_cast<int>(radius); ++dx)
            {
                if (dx * dx + dy * dy <= r2)
                {
                    const int px = static_cast<int>(cx) + dx;
                    const int py = static_cast<int>(cy) + dy;
                    if (px >= 0 && px < static_cast<int>(w) && py >= 0 && py < static_cast<int>(h))
                    {
                        uint8_t *p = &img[(static_cast<size_t>(py) * w + static_cast<size_t>(px)) * 4u];
                        p[0] = r;
                        p[1] = g;
                        p[2] = b;
                        p[3] = 255u;
                    }
                }
            }
        }
    }

    void applyCpuSobel(const std::vector<uint8_t> &src, std::vector<uint8_t> &dst,
        uint32_t w, uint32_t h, uint32_t startX)
    {
        dst = src;
        if (w < 3u || h < 3u || src.size() < static_cast<size_t>(w) * h * 4u)
        {
            return;
        }
        auto luma = [&](uint32_t x, uint32_t y) -> float {
            const uint8_t *p = &src[(static_cast<size_t>(y) * w + x) * 4u];
            return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
        };

        const uint32_t xBegin = std::max<uint32_t>(1u, startX);
        for (uint32_t y = 1u; y + 1u < h; ++y)
        {
            for (uint32_t x = xBegin; x + 1u < w; ++x)
            {
                const float gx =
                    -luma(x - 1, y - 1) + luma(x + 1, y - 1)
                    - 2.0f * luma(x - 1, y) + 2.0f * luma(x + 1, y)
                    - luma(x - 1, y + 1) + luma(x + 1, y + 1);
                const float gy =
                    -luma(x - 1, y - 1) - 2.0f * luma(x, y - 1) - luma(x + 1, y - 1)
                    + luma(x - 1, y + 1) + 2.0f * luma(x, y + 1) + luma(x + 1, y + 1);
                const float mag = std::min(255.0f, std::sqrt(gx * gx + gy * gy) * 0.85f);
                const uint8_t edge = static_cast<uint8_t>(mag);
                const uint8_t *orig = &src[(static_cast<size_t>(y) * w + x) * 4u];
                uint8_t *out = &dst[(static_cast<size_t>(y) * w + x) * 4u];
                // 霓虹青绿边缘 + 保留 22% 原色调，直观区分 CPU 侧真实像素处理
                out[0] = static_cast<uint8_t>(std::min(255, static_cast<int>(orig[0] * 0.22f) + edge / 5));
                out[1] = static_cast<uint8_t>(std::min(255, static_cast<int>(orig[1] * 0.22f) + edge));
                out[2] = static_cast<uint8_t>(std::min(255, static_cast<int>(orig[2] * 0.25f) + (edge * 9) / 10));
                out[3] = 255u;
            }
        }
        // 半屏对比分割线
        if (startX > 0u && startX < w)
        {
            for (uint32_t y = 0; y < h; ++y)
            {
                uint8_t *p = &dst[(static_cast<size_t>(y) * w + startX) * 4u];
                p[0] = 255u;
                p[1] = 255u;
                p[2] = 255u;
                p[3] = 255u;
            }
        }
    }

    void blitNearestRGBA(std::vector<uint8_t> &canvas, uint32_t cw, uint32_t ch,
        const std::vector<uint8_t> &src, uint32_t sw, uint32_t sh,
        uint32_t dx, uint32_t dy, uint32_t dw, uint32_t dh)
    {
        if (src.size() < static_cast<size_t>(sw) * sh * 4u || dw == 0u || dh == 0u)
        {
            return;
        }
        for (uint32_t y = 0; y < dh; ++y)
        {
            const uint32_t cy = dy + y;
            if (cy >= ch) continue;
            const uint32_t sy = std::min(sh - 1u, (y * sh) / dh);
            for (uint32_t x = 0; x < dw; ++x)
            {
                const uint32_t cx = dx + x;
                if (cx >= cw) continue;
                const uint32_t sx = std::min(sw - 1u, (x * sw) / dw);
                const uint8_t *sp = &src[(static_cast<size_t>(sy) * sw + sx) * 4u];
                uint8_t *dp = &canvas[(static_cast<size_t>(cy) * cw + cx) * 3u];
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
            }
        }
    }

    void fillRectRGB(std::vector<uint8_t> &canvas, uint32_t cw, uint32_t ch,
        uint32_t dx, uint32_t dy, uint32_t dw, uint32_t dh,
        uint8_t r, uint8_t g, uint8_t b)
    {
        for (uint32_t y = 0; y < dh; ++y)
        {
            const uint32_t cy = dy + y;
            if (cy >= ch) continue;
            for (uint32_t x = 0; x < dw; ++x)
            {
                const uint32_t cx = dx + x;
                if (cx >= cw) continue;
                uint8_t *dp = &canvas[(static_cast<size_t>(cy) * cw + cx) * 3u];
                dp[0] = r;
                dp[1] = g;
                dp[2] = b;
            }
        }
    }
}

//------------------------------------------------------------------------------

ReadbackApp::ReadbackApp()
{
}

ReadbackApp::~ReadbackApp()
{
}

//------------------------------------------------------------------------------

TResult ReadbackApp::go(int32_t argc, char *argv[])
{
    Tiny3D::Agent *theEngine = T3D_NEW Tiny3D::Agent();

    TResult ret = theEngine->init(argc, argv, false, true);
    if (ret == T3D_OK)
    {
        theEngine->run();
    }

    T3D_SAFE_DELETE(theEngine);
    return (ret == T3D_OK) ? mExitCode : ret;
}

//------------------------------------------------------------------------------

void ReadbackApp::parseArgs(int32_t argc, char *argv[])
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
        else if (arg.rfind("--dump-ppm=", 0) == 0)
        {
            mDumpPpmPath = arg.substr(11);
        }
        else if (arg == "--paused")
        {
            mPaused = true;
        }
    }
}

//------------------------------------------------------------------------------

TResult ReadbackApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    parseArgs(argc, argv);

    Settings &settings = T3D_AGENT.getSettings();
    settings.renderSettings.resizable = true;
    settings.renderSettings.title = TINY3D_SAMPLE_NAME;

    RenderWindowPtr rw;
    TResult ret = T3D_AGENT.createDefaultRenderWindow(rw, true);
    if (T3D_FAILED(ret) || rw == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create render window (%d) !", ret);
        return T3D_FAILED(ret) ? ret : T3D_ERR_FAIL;
    }
    T3D_AGENT.addRenderWindow(rw);

    mWindowRT = RenderTarget::create(rw);
    if (mWindowRT == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create window RenderTarget !");
        return T3D_ERR_FAIL;
    }

    mReadbackSupported = T3D_AGENT.getRenderCapabilities().supportsReadback;
    if (!initResources())
    {
        releaseResources();
        return T3D_ERR_FAIL;
    }

    mLastFrameTime = std::chrono::steady_clock::now();
    mLastTitleUpdateTime = mLastFrameTime;
    mReady = true;

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rendererName = (renderer != nullptr) ? renderer->getName().c_str() : "Unknown";
    T3D_LOG_INFO(LOG_TAG_APP,
        "========================================================================");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  Tiny3D ReadbackApp [%s] supportsReadback=%d",
        rendererName, mReadbackSupported ? 1 : 0);
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Top Bar    : Green=ALL PASS, Red=FAIL (+6 per-item status LEDs)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Q1 (Top-L) : Live GPU Offscreen Render (%ux%u unaligned RGBA8 RT + ROI box)", kLiveW, kLiveH);
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Q2 (Top-R) : CPU Readback Round-Trip (map->unmap->CPU Sobel & Crosshair->updateTexture)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Q3 (Bot-L) : Same-RT Dual Snapshots Reverse-Order Unmap (Snap#1 Coral | Snap#2 Teal)");
    T3D_LOG_INFO(LOG_TAG_APP,
        "  - Q4 (Bot-R) : Left=ROI %ux%u Exact-Byte Zoom | Right=MSAA 4x Resolve Readback", kRoiW, kRoiH);
    T3D_LOG_INFO(LOG_TAG_APP,
        "  Controls: [Space] Pause | [Arrows] Move ROI | [A] Auto ROI | [I] CPU Filter | [ESC] Quit");
    T3D_LOG_INFO(LOG_TAG_APP,
        "========================================================================");

    updateWindowTitle();
    return T3D_OK;
}

//------------------------------------------------------------------------------

bool ReadbackApp::initResources()
{
    if (!createReadbackShaders(mShaders))
    {
        return false;
    }

    RHIRendererPtr activeRenderer = T3D_AGENT.getActiveRHIRenderer();
    mIsOpenGL = (activeRenderer != nullptr)
        && (activeRenderer->getName() == RHIRenderer::OPENGL4
            || activeRenderer->getName() == RHIRenderer::OPENGLES3);

    mSolidDecl = createPosUVColorDecl(mShaders.solidVS.get());
    mSpinDecl = createPosUVColorDecl(mShaders.spinVS.get());
    if (mSolidDecl == nullptr || mSpinDecl == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create VertexDeclarations !");
        return false;
    }

    // 管线状态
    BlendDesc blendDesc {};
    blendDesc.RenderTargetStates[0].BlendEnable = false;
    blendDesc.RenderTargetStates[0].ColorMask = kWriteMaskAll;
    mBlend = T3D_RENDER_STATE_MGR.loadBlendState(blendDesc);

    RasterizerDesc rastDesc {};
    rastDesc.CullMode = CullingMode::kNone;
    rastDesc.ScissorEnable = false;
    mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rastDesc);

    DepthStencilDesc dsDesc {};
    dsDesc.DepthTestEnable = false;
    dsDesc.DepthWriteEnable = false;
    mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dsDesc);

    SamplerDesc linDesc {};
    linDesc.MinFilter = FilterOptions::kLinear;
    linDesc.MagFilter = FilterOptions::kLinear;
    linDesc.MipFilter = FilterOptions::kPoint;
    linDesc.AddressU = TextureAddressMode::kClamp;
    linDesc.AddressV = TextureAddressMode::kClamp;
    linDesc.AddressW = TextureAddressMode::kClamp;
    mLinearSampler = T3D_RENDER_STATE_MGR.loadSamplerState(linDesc);

    SamplerDesc ptDesc {};
    ptDesc.MinFilter = FilterOptions::kPoint;
    ptDesc.MagFilter = FilterOptions::kPoint;
    ptDesc.MipFilter = FilterOptions::kPoint;
    ptDesc.AddressU = TextureAddressMode::kClamp;
    ptDesc.AddressV = TextureAddressMode::kClamp;
    ptDesc.AddressW = TextureAddressMode::kClamp;
    mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(ptDesc);

    if (mBlend == nullptr || mRaster == nullptr || mDepthOff == nullptr
        || mLinearSampler == nullptr || mPointSampler == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create render states !");
        return false;
    }

    // 常量缓冲池（避免帧内同 CB 多 draw 覆盖）
    // GL4 / GLES3 按 ConstantBuffer::getName() 与 GLSL uniform block 名匹配绑定，
    // 必须与着色器内的 `ReadbackDemoCB` 一致；loadConstantBuffer 每次生成独立 UUID 不会复用。
    const DemoCB initCB { { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 0.0f } };
    for (uint32_t i = 0; i < 16u; ++i)
    {
        char debugName[64];
        snprintf(debugName, sizeof(debugName), "ReadbackDemoCB_%u", i);
        mCBs[i] = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
            "ReadbackDemoCB", 0u, makeOwnedBuffer(&initCB, sizeof(initCB)),
            MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
        if (mCBs[i] == nullptr)
        {
            T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create ConstantBuffer %u !", i);
            return false;
        }
        mCBs[i]->setDebugName(debugName);
    }

    // 顶部状态条与 6 枚分项状态灯
    mStatusBarVB = makeQuadVB(-0.98f, 0.91f, 0.42f, 0.98f, 0.0f);
    for (uint32_t i = 0; i < 6u; ++i)
    {
        const float x0 = 0.45f + static_cast<float>(i) * 0.088f;
        const float x1 = x0 + 0.074f;
        mLedVBs[i] = makeQuadVB(x0, 0.91f, x1, 0.98f, 0.0f);
    }

    // 2x2 四象限布局（Q1 采样离屏 FBO，OpenGL 下 FBO 纹理 v=1 为顶边，需翻转 V；
    // Q2/Q3/Q4 均为 updateTexture 上传的 top-down CPU 图像，所有后端保持一致无需翻转）
    mQ1VB      = makeQuadVB(-0.98f,  0.03f, -0.02f,  0.88f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, mIsOpenGL);
    mQ2VB      = makeQuadVB( 0.02f,  0.03f,  0.98f,  0.88f, 0.0f);
    mQ3LeftVB  = makeQuadVB(-0.98f, -0.96f, -0.51f, -0.03f, 0.0f);
    mQ3RightVB = makeQuadVB(-0.49f, -0.96f, -0.02f, -0.03f, 0.0f);
    mQ4LeftVB  = makeQuadVB( 0.02f, -0.96f,  0.49f, -0.03f, 0.0f);
    mQ4RightVB = makeQuadVB( 0.51f, -0.96f,  0.98f, -0.03f, 0.0f);

    // 象限分隔细线
    mBorderVBs[0] = makeQuadVB(-0.006f, -0.97f,  0.006f,  0.89f, 0.0f);
    mBorderVBs[1] = makeQuadVB(-0.99f,  -0.008f, 0.99f,   0.008f, 0.0f);
    mBorderVBs[2] = makeQuadVB(-0.504f, -0.96f, -0.496f, -0.03f, 0.0f);
    mBorderVBs[3] = makeQuadVB( 0.496f, -0.96f,  0.504f, -0.03f, 0.0f);

    // 六叶彩色风车几何（用于 Q1 离屏场景）
    {
        std::vector<PosUVColorVertex> verts;
        constexpr uint32_t kBlades = 6u;
        constexpr float kPi = 3.14159265358979f;
        const float palette[6][3] = {
            { 0.98f, 0.30f, 0.30f },
            { 0.98f, 0.72f, 0.18f },
            { 0.25f, 0.92f, 0.48f },
            { 0.18f, 0.85f, 0.96f },
            { 0.45f, 0.48f, 0.99f },
            { 0.95f, 0.32f, 0.88f },
        };
        for (uint32_t i = 0; i < kBlades; ++i)
        {
            const float a0 = (2.0f * kPi * i) / kBlades;
            const float a1 = a0 + 0.42f;
            const float a2 = a0 + 0.68f;
            const float rOut = 0.74f;
            const float rMid = 0.24f;
            const float cr = palette[i][0];
            const float cg = palette[i][1];
            const float cb = palette[i][2];
            verts.push_back({ { 0.0f, 0.0f, 0.5f }, { 0.5f, 0.5f }, { 1.0f, 1.0f, 1.0f, 1.0f } });
            verts.push_back({ { std::cos(a0) * rOut, std::sin(a0) * rOut, 0.5f }, { 1.0f, 0.0f }, { cr, cg, cb, 1.0f } });
            verts.push_back({ { std::cos(a1) * rOut * 0.86f, std::sin(a1) * rOut * 0.86f, 0.5f }, { 0.0f, 1.0f }, { cr * 0.7f, cg * 0.7f, cb * 0.7f, 1.0f } });

            verts.push_back({ { 0.0f, 0.0f, 0.5f }, { 0.5f, 0.5f }, { 1.0f, 1.0f, 1.0f, 1.0f } });
            verts.push_back({ { std::cos(a1) * rOut * 0.86f, std::sin(a1) * rOut * 0.86f, 0.5f }, { 1.0f, 0.0f }, { cr * 0.7f, cg * 0.7f, cb * 0.7f, 1.0f } });
            verts.push_back({ { std::cos(a2) * rMid, std::sin(a2) * rMid, 0.5f }, { 0.0f, 1.0f }, { 0.15f, 0.20f, 0.35f, 1.0f } });
        }
        mPinwheelVertCount = static_cast<uint32_t>(verts.size());
        mPinwheelVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), mPinwheelVertCount,
            makeOwnedBuffer(verts.data(), verts.size() * sizeof(PosUVColorVertex)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    // 亮金菱形
    {
        const PosUVColorVertex d[6] = {
            { {  0.00f,  0.34f, 0.3f }, { 0.5f, 0.0f }, { 1.00f, 0.90f, 0.25f, 1.0f } },
            { {  0.24f,  0.00f, 0.3f }, { 1.0f, 0.5f }, { 0.98f, 0.62f, 0.12f, 1.0f } },
            { {  0.00f, -0.34f, 0.3f }, { 0.5f, 1.0f }, { 1.00f, 0.90f, 0.25f, 1.0f } },
            { {  0.00f,  0.34f, 0.3f }, { 0.5f, 0.0f }, { 1.00f, 0.90f, 0.25f, 1.0f } },
            { {  0.00f, -0.34f, 0.3f }, { 0.5f, 1.0f }, { 1.00f, 0.90f, 0.25f, 1.0f } },
            { { -0.24f,  0.00f, 0.3f }, { 0.0f, 0.5f }, { 0.98f, 0.62f, 0.12f, 1.0f } },
        };
        mDiamondVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 6,
            makeOwnedBuffer(d, sizeof(d)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);

        // 纯白大菱形（供 Snap #2 乘以品红 tint 呈现饱满高对比品红色）
        const PosUVColorVertex wd[6] = {
            { {  0.00f,  0.66f, 0.3f }, { 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { {  0.48f,  0.00f, 0.3f }, { 1.0f, 0.5f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { {  0.00f, -0.66f, 0.3f }, { 0.5f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { {  0.00f,  0.66f, 0.3f }, { 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { {  0.00f, -0.66f, 0.3f }, { 0.5f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { -0.48f,  0.00f, 0.3f }, { 0.0f, 0.5f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
        };
        mWhiteDiamondVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 6,
            makeOwnedBuffer(wd, sizeof(wd)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    // 尖锐五角星（高对比度斜边，适合 MSAA 4x Resolve 与快照验证）
    {
        std::vector<PosUVColorVertex> verts;
        constexpr uint32_t kPts = 5u;
        constexpr float kPi = 3.14159265358979f;
        for (uint32_t i = 0; i < kPts * 2u; ++i)
        {
            const float a0 = (kPi * i) / kPts + kPi * 0.5f;
            const float a1 = (kPi * (i + 1u)) / kPts + kPi * 0.5f;
            const float r0 = (i % 2u == 0u) ? 0.78f : 0.30f;
            const float r1 = ((i + 1u) % 2u == 0u) ? 0.78f : 0.30f;
            verts.push_back({ { 0.0f, 0.0f, 0.4f }, { 0.5f, 0.5f }, { 1.0f, 1.0f, 1.0f, 1.0f } });
            verts.push_back({ { std::cos(a0) * r0, std::sin(a0) * r0, 0.4f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } });
            verts.push_back({ { std::cos(a1) * r1, std::sin(a1) * r1, 0.4f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } });
        }
        mStarVertCount = static_cast<uint32_t>(verts.size());
        mStarVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), mStarVertCount,
            makeOwnedBuffer(verts.data(), verts.size() * sizeof(PosUVColorVertex)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    // Q1 四角颜色锚点（用于 CPU 逐帧核验朝向、行距与通道）
    mCornerTLVB = makeQuadVB(-1.00f,  0.80f, -0.82f,  1.00f, 0.1f, 0.92f, 0.18f, 0.18f, 1.0f); // Red
    mCornerTRVB = makeQuadVB( 0.82f,  0.80f,  1.00f,  1.00f, 0.1f, 0.18f, 0.92f, 0.26f, 1.0f); // Green
    mCornerBLVB = makeQuadVB(-1.00f, -1.00f, -0.82f, -0.80f, 0.1f, 0.18f, 0.45f, 0.96f, 1.0f); // Blue
    mCornerBRVB = makeQuadVB( 0.82f, -1.00f,  1.00f, -0.80f, 0.1f, 0.96f, 0.86f, 0.16f, 1.0f); // Yellow

    // 动态 ROI 指示框（4 条细边，共 24 顶点）
    {
        std::vector<PosUVColorVertex> boxInit(24);
        mRoiBoxVB = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 24,
            makeOwnedBuffer(boxInit.data(), boxInit.size() * sizeof(PosUVColorVertex)),
            MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
    }

    // 离屏可读回 RenderTexture（带 kCPURead）
    const uint32_t rtCpuAcc = mReadbackSupported ? static_cast<uint32_t>(kCPURead) : static_cast<uint32_t>(kCPUNone);
    mLiveRT = T3D_TEXTURE_MGR.createRenderTexture(
        "ReadbackApp_LiveRT", kLiveW, kLiveH, PixelFormat::E_PF_R8G8B8A8,
        1u, 1u, 0u, true, rtCpuAcc);
    mSnapRT = T3D_TEXTURE_MGR.createRenderTexture(
        "ReadbackApp_SnapRT", kSnapW, kSnapH, PixelFormat::E_PF_R8G8B8A8,
        1u, 1u, 0u, true, rtCpuAcc);
    mMsaaRT = T3D_TEXTURE_MGR.createRenderTexture(
        "ReadbackApp_MsaaRT", kMsaaW, kMsaaH, PixelFormat::E_PF_R8G8B8A8,
        1u, 4u, 0u, true, rtCpuAcc);
    if (mLiveRT == nullptr || mSnapRT == nullptr || mMsaaRT == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create offscreen RenderTextures !");
        return false;
    }

    mLiveTarget = RenderTarget::create(mLiveRT.get());
    mSnapTarget = RenderTarget::create(mSnapRT.get());
    mMsaaTarget = RenderTarget::create(mMsaaRT.get());
    if (mLiveTarget == nullptr || mSnapTarget == nullptr || mMsaaTarget == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create offscreen RenderTargets !");
        return false;
    }

    // CPU 回传显示的 2D 纹理
    auto createDisplayTex = [](PixelBuffer2DDesc &desc, uint32_t w, uint32_t h) -> PixelBuffer2DPtr {
        std::vector<uint8_t> init(static_cast<size_t>(w) * h * 4u, 32u);
        for (size_t i = 3; i < init.size(); i += 4u) init[i] = 255u;
        desc = PixelBuffer2DDesc{};
        desc.width = w;
        desc.height = h;
        desc.mipmaps = 1u;
        desc.arraySize = 1u;
        desc.format = PixelFormat::E_PF_R8G8B8A8;
        desc.shaderReadable = true;
        desc.gpuAccess = kGPUShaderResource;
        desc.buffer = makeOwnedBuffer(init.data(), init.size());
        return T3D_RENDER_BUFFER_MGR.loadPixelBuffer2D(&desc, MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    };

    mDispMirror = createDisplayTex(mDispMirrorDesc, kLiveW, kLiveH);
    mDispSnap1  = createDisplayTex(mDispSnap1Desc,  kSnapW, kSnapH);
    mDispSnap2  = createDisplayTex(mDispSnap2Desc,  kSnapW, kSnapH);
    mDispRoi    = createDisplayTex(mDispRoiDesc,    kRoiW,  kRoiH);
    mDispMsaa   = createDisplayTex(mDispMsaaDesc,   kMsaaW, kMsaaH);

    // 线性缓冲读回验证资源（非 4 字节对齐 77B VB、64B IB、256B 动态 CB、无权限对照 VB）
    mVerifyVbData = buildPattern(77u, 1u);
    mVerifyIbData = buildPattern(64u, 2u);
    mVerifyCbV1   = buildPattern(256u, 3u);
    mVerifyCbV2   = buildPattern(256u, 7u);

    mVerifyVb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
        1u, 77u, makeOwnedBuffer(mVerifyVbData.data(), mVerifyVbData.size()),
        MemoryType::kVRAM, Usage::kStatic, rtCpuAcc);
    mVerifyIb = T3D_RENDER_BUFFER_MGR.loadIndexBuffer(
        IndexType::E_IT_32BITS, 16u, makeOwnedBuffer(mVerifyIbData.data(), mVerifyIbData.size()),
        MemoryType::kVRAM, Usage::kStatic, rtCpuAcc);
    mVerifyCbSrc = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
        "ReadbackApp_VerifyCBSrc", 0u, makeOwnedBuffer(mVerifyCbV1.data(), mVerifyCbV1.size()),
        MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
    mVerifyCb = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
        "ReadbackApp_VerifyCB", 0u, makeOwnedBuffer(mVerifyCbV1.data(), mVerifyCbV1.size()),
        MemoryType::kVRAM, Usage::kStatic, rtCpuAcc);
    mVerifyNoReadVb = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
        1u, 32u, makeOwnedBuffer(mVerifyIbData.data(), 32u),
        MemoryType::kVRAM, Usage::kStatic, kCPUNone);

    if (mDispMirror == nullptr || mDispSnap1 == nullptr || mDispSnap2 == nullptr
        || mDispRoi == nullptr || mDispMsaa == nullptr
        || mVerifyVb == nullptr || mVerifyIb == nullptr
        || mVerifyCbSrc == nullptr || mVerifyCb == nullptr || mVerifyNoReadVb == nullptr)
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: failed to create display or verify buffers !");
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------

void ReadbackApp::releaseResources()
{
    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx != nullptr)
    {
        ctx->resetRenderTarget();
    }

    mLiveTarget = nullptr;
    mSnapTarget = nullptr;
    mMsaaTarget = nullptr;

    if (mLiveRT != nullptr) { T3D_TEXTURE_MGR.unload(mLiveRT); mLiveRT = nullptr; }
    if (mSnapRT != nullptr) { T3D_TEXTURE_MGR.unload(mSnapRT); mSnapRT = nullptr; }
    if (mMsaaRT != nullptr) { T3D_TEXTURE_MGR.unload(mMsaaRT); mMsaaRT = nullptr; }

    mDispMirror = nullptr;
    mDispSnap1 = nullptr;
    mDispSnap2 = nullptr;
    mDispRoi = nullptr;
    mDispMsaa = nullptr;

    mVerifyVb = nullptr;
    mVerifyIb = nullptr;
    mVerifyCbSrc = nullptr;
    mVerifyCb = nullptr;
    mVerifyNoReadVb = nullptr;

    mStatusBarVB = nullptr;
    for (uint32_t i = 0; i < 6u; ++i) mLedVBs[i] = nullptr;
    mQ1VB = nullptr;
    mQ2VB = nullptr;
    mQ3LeftVB = nullptr;
    mQ3RightVB = nullptr;
    mQ4LeftVB = nullptr;
    mQ4RightVB = nullptr;
    for (uint32_t i = 0; i < 4u; ++i) mBorderVBs[i] = nullptr;

    mPinwheelVB = nullptr;
    mDiamondVB = nullptr;
    mWhiteDiamondVB = nullptr;
    mStarVB = nullptr;
    mCornerTLVB = nullptr;
    mCornerTRVB = nullptr;
    mCornerBLVB = nullptr;
    mCornerBRVB = nullptr;
    mRoiBoxVB = nullptr;

    for (uint32_t i = 0; i < 16u; ++i) mCBs[i] = nullptr;

    mLinearSampler = nullptr;
    mPointSampler = nullptr;
    mDepthOff = nullptr;
    mRaster = nullptr;
    mBlend = nullptr;
    mSpinDecl = nullptr;
    mSolidDecl = nullptr;
    mShaders = {};
    mWindowRT = nullptr;
}

//------------------------------------------------------------------------------

bool ReadbackApp::pollEvents()
{
    if (!SampleWindowApp::pollEvents())
    {
        return false;
    }

    if (mMaxFrames > 0u && mRenderedFrames >= mMaxFrames)
    {
        return false;
    }

    if (Input::getInstancePtr() != nullptr)
    {
        const uint32_t step = 8u;
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_ESCAPE))
        {
            return false;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_SPACE))
        {
            mPaused = !mPaused;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_A))
        {
            mAutoRoi = true;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_I))
        {
            mEffectMode = static_cast<CpuEffectMode>((static_cast<uint32_t>(mEffectMode) + 1u) % 3u);
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_LEFT))
        {
            mAutoRoi = false;
            mRoiX = (mRoiX > step) ? (mRoiX - step) : 0u;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_RIGHT))
        {
            mAutoRoi = false;
            mRoiX = std::min(kLiveW - kRoiW, mRoiX + step);
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_UP))
        {
            mAutoRoi = false;
            mRoiY = (mRoiY > step) ? (mRoiY - step) : 0u;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_DOWN))
        {
            mAutoRoi = false;
            mRoiY = std::min(kLiveH - kRoiH, mRoiY + step);
        }
    }

    return true;
}

//------------------------------------------------------------------------------

void ReadbackApp::onPreRender()
{
    if (!mReady)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::min(0.05f, std::chrono::duration<float>(now - mLastFrameTime).count());
    mLastFrameTime = now;

    if (!mPaused)
    {
        mAnimTime += (mMaxFrames > 0u) ? 0.055f : dt;
    }

    if (mAutoRoi)
    {
        const float cx = 0.5f + 0.34f * std::cos(mAnimTime * 0.85f);
        const float cy = 0.5f + 0.32f * std::sin(mAnimTime * 1.15f);
        const uint32_t maxX = kLiveW - kRoiW;
        const uint32_t maxY = kLiveH - kRoiH;
        mRoiX = std::min(maxX, static_cast<uint32_t>(std::max(0.0f, cx * static_cast<float>(maxX))));
        mRoiY = std::min(maxY, static_cast<uint32_t>(std::max(0.0f, cy * static_cast<float>(maxY))));
    }

    // 首帧在帧外检验“帧外 map 必须被拒绝”负例
    if (mReadbackSupported && !mNegTestsDone)
    {
        RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx != nullptr)
        {
            const bool oobBufRejected = !ctx->map(mVerifyVb.get(), 0, 8).isValid();
            ReadbackRegion r {};
            const bool oobTexRejected = !ctx->map(mLiveRT->getPixelBuffer(), r).isValid();
            if (!oobBufRejected || !oobTexRejected)
            {
                mStatus.negOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: [FAIL] out-of-frame map was not rejected !");
            }
            else
            {
                ++mStatus.totalPass;
            }
        }
    }
}

//------------------------------------------------------------------------------

void ReadbackApp::onRender()
{
    if (!mReady)
    {
        return;
    }

    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (ctx == nullptr || rw == nullptr)
    {
        return;
    }

    const uint32_t winW = rw->getDescriptor().Width;
    const uint32_t winH = rw->getDescriptor().Height;
    if (winW == 0u || winH == 0u)
    {
        return;
    }

    auto writeCB = [&](uint32_t idx, float r, float g, float b, float a,
        float angle = 0.0f, float aspect = 1.0f, float ox = 0.0f, float oy = 0.0f) {
        DemoCB cb { { r, g, b, a }, { angle, aspect, ox, oy } };
        Buffer view;
        view.Data = reinterpret_cast<uint8_t *>(&cb);
        view.DataSize = sizeof(cb);
        ctx->writeBuffer(mCBs[idx].get(), view, true, 0u);
    };

    const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    const float t = mAnimTime;

    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
    ctx->setBlendState(mBlend.get());
    ctx->setRasterizerState(mRaster.get());
    ctx->setDepthStencilState(mDepthOff.get());

    // =========================================================================
    // Pass 1：渲染 Q1 离屏非对齐 RT (257x193)，随后录制整帧 + ROI 局部读回票据
    // =========================================================================
    if (T3D_SUCCEEDED(ctx->setRenderTarget(mLiveTarget.get())))
    {
        ctx->setViewport(fullVP);
        ctx->clearColor(ColorRGBA(0.07f, 0.11f, 0.22f, 1.0f));

        // 旋转彩色六叶风车
        ctx->setVertexDeclaration(mSpinDecl.get());
        ctx->setVertexShader(mShaders.spinVS.get());
        ctx->setPixelShader(mShaders.solidPS.get());
        const float liveAspect = static_cast<float>(kLiveW) / static_cast<float>(kLiveH);
        writeCB(0, 1.0f, 1.0f, 1.0f, 1.0f, t * 1.1f, liveAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[0] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mPinwheelVB.get());
        ctx->render(mPinwheelVertCount, 0);

        // 反向旋转的轨道亮金菱形
        writeCB(1, 1.0f, 1.0f, 1.0f, 1.0f, -t * 1.6f, liveAspect,
            0.35f * std::cos(t * 0.9f), 0.30f * std::sin(t * 1.3f));
        {
            ConstantBuffers cbs { mCBs[1] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mDiamondVB.get());
        ctx->render(6, 0);

        // 四角锚点色块（TL 红 / TR 绿 / BL 蓝 / BR 黄，供 CPU 校验朝向与步距）
        ctx->setVertexDeclaration(mSolidDecl.get());
        ctx->setVertexShader(mShaders.solidVS.get());
        ctx->setPixelShader(mShaders.solidPS.get());
        writeCB(2, 1.0f, 1.0f, 1.0f, 1.0f);
        {
            ConstantBuffers cbs { mCBs[2] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mCornerTLVB.get()); ctx->render(6, 0);
        bindVB(ctx, mCornerTRVB.get()); ctx->render(6, 0);
        bindVB(ctx, mCornerBLVB.get()); ctx->render(6, 0);
        bindVB(ctx, mCornerBRVB.get()); ctx->render(6, 0);

        // 在 Q1 上叠加巡游 ROI 青色指示框
        const float nx0 = (2.0f * static_cast<float>(mRoiX) / static_cast<float>(kLiveW)) - 1.0f;
        const float nx1 = (2.0f * static_cast<float>(mRoiX + kRoiW) / static_cast<float>(kLiveW)) - 1.0f;
        const float nyTop = 1.0f - (2.0f * static_cast<float>(mRoiY) / static_cast<float>(kLiveH));
        const float nyBot = 1.0f - (2.0f * static_cast<float>(mRoiY + kRoiH) / static_cast<float>(kLiveH));
        const float bw = 4.0f / static_cast<float>(kLiveW);
        const float bh = 4.0f / static_cast<float>(kLiveH);
        auto appendRect = [](std::vector<PosUVColorVertex> &out, float x0, float y0, float x1, float y1) {
            const float c[4] = { 0.15f, 0.98f, 0.98f, 1.0f };
            out.push_back({ { x0, y1, 0.05f }, { 0.0f, 0.0f }, { c[0], c[1], c[2], c[3] } });
            out.push_back({ { x1, y1, 0.05f }, { 1.0f, 0.0f }, { c[0], c[1], c[2], c[3] } });
            out.push_back({ { x0, y0, 0.05f }, { 0.0f, 1.0f }, { c[0], c[1], c[2], c[3] } });
            out.push_back({ { x1, y1, 0.05f }, { 1.0f, 0.0f }, { c[0], c[1], c[2], c[3] } });
            out.push_back({ { x1, y0, 0.05f }, { 1.0f, 1.0f }, { c[0], c[1], c[2], c[3] } });
            out.push_back({ { x0, y0, 0.05f }, { 0.0f, 1.0f }, { c[0], c[1], c[2], c[3] } });
        };
        std::vector<PosUVColorVertex> roiVerts;
        roiVerts.reserve(24);
        appendRect(roiVerts, nx0, nyTop - bh, nx1, nyTop);
        appendRect(roiVerts, nx0, nyBot,      nx1, nyBot + bh);
        appendRect(roiVerts, nx0, nyBot,      nx0 + bw, nyTop);
        appendRect(roiVerts, nx1 - bw, nyBot, nx1, nyTop);
        {
            Buffer view;
            view.Data = reinterpret_cast<uint8_t *>(roiVerts.data());
            view.DataSize = roiVerts.size() * sizeof(PosUVColorVertex);
            ctx->writeBuffer(mRoiBoxVB.get(), view, true, 0u);
        }
        bindVB(ctx, mRoiBoxVB.get());
        ctx->render(24, 0);

        // 发起整帧读回 + 局部 ROI 读回
        if (mReadbackSupported)
        {
            ReadbackRegion fullReg {};
            mHFull = ctx->map(mLiveRT->getPixelBuffer(), fullReg);

            mRecordedRoiX = mRoiX;
            mRecordedRoiY = mRoiY;
            const uint32_t readbackRoiY = mIsOpenGL ? (kLiveH - mRecordedRoiY - kRoiH) : mRecordedRoiY;
            ReadbackRegion roiReg {};
            roiReg.offset = Vector3(static_cast<float>(mRecordedRoiX), static_cast<float>(readbackRoiY), 0.0f);
            roiReg.size   = Vector3(static_cast<float>(kRoiW), static_cast<float>(kRoiH), 0.0f);
            mHRoi = ctx->map(mLiveRT->getPixelBuffer(), roiReg);
        }
    }

    // =========================================================================
    // Pass 2：同一 RT 帧内双快照（Snap #1 暖红底金星 -> map -> Snap #2 青蓝底品红菱形 -> map）
    // =========================================================================
    if (T3D_SUCCEEDED(ctx->setRenderTarget(mSnapTarget.get())))
    {
        ctx->setViewport(fullVP);
        const float snapAspect = static_cast<float>(kSnapW) / static_cast<float>(kSnapH);
        ctx->setVertexDeclaration(mSpinDecl.get());
        ctx->setVertexShader(mShaders.spinVS.get());
        ctx->setPixelShader(mShaders.solidPS.get());

        // Snapshot #1：暖珊瑚红底 + 旋转亮金五角星
        ctx->clearColor(ColorRGBA(0.76f, 0.22f, 0.16f, 1.0f));
        writeCB(3, 1.0f, 0.88f, 0.20f, 1.0f, t * 1.3f, snapAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[3] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mStarVB.get());
        ctx->render(mStarVertCount, 0);
        if (mReadbackSupported)
        {
            ReadbackRegion reg {};
            mHSnap1 = ctx->map(mSnapRT->getPixelBuffer(), reg);
        }

        // Snapshot #2（同一个 mSnapRT！）：深青蓝底 + 反向旋转亮品红大菱形
        ctx->clearColor(ColorRGBA(0.08f, 0.44f, 0.62f, 1.0f));
        writeCB(4, 1.0f, 0.25f, 0.90f, 1.0f, -t * 1.5f, snapAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[4] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mWhiteDiamondVB.get());
        ctx->render(6, 0);
        if (mReadbackSupported)
        {
            ReadbackRegion reg {};
            mHSnap2 = ctx->map(mSnapRT->getPixelBuffer(), reg);
        }
    }

    // =========================================================================
    // Pass 3：MSAA 4x 离屏 RT 渲染高对比度旋转斜边白星，直接 map() 验证自动 Resolve 读回
    // =========================================================================
    if (T3D_SUCCEEDED(ctx->setRenderTarget(mMsaaTarget.get())))
    {
        ctx->setViewport(fullVP);
        ctx->clearColor(ColorRGBA(0.16f, 0.07f, 0.24f, 1.0f));

        const float msaaAspect = static_cast<float>(kMsaaW) / static_cast<float>(kMsaaH);
        ctx->setVertexDeclaration(mSpinDecl.get());
        ctx->setVertexShader(mShaders.spinVS.get());
        ctx->setPixelShader(mShaders.solidPS.get());
        writeCB(5, 0.98f, 0.98f, 1.0f, 1.0f, t * 0.75f + 0.31f, msaaAspect, 0.0f, 0.0f);
        {
            ConstantBuffers cbs { mCBs[5] };
            ctx->setVSConstantBuffers(0, cbs);
        }
        bindVB(ctx, mStarVB.get());
        ctx->render(mStarVertCount, 0);

        if (mReadbackSupported)
        {
            ReadbackRegion reg {};
            mHMsaa = ctx->map(mMsaaRT->getPixelBuffer(), reg);
        }
    }

    // =========================================================================
    // 线性缓冲（VB/IB/动态 CB V1->V2）实时读回 + 首帧负例契约检验
    // =========================================================================
    if (mReadbackSupported)
    {
        const uint8_t frameSeed = static_cast<uint8_t>((mRenderedFrames * 7u + 3u) & 0xFFu);
        mVerifyCbV1 = buildPattern(256u, frameSeed);
        mVerifyCbV2 = buildPattern(256u, static_cast<uint8_t>(frameSeed + 19u));

        Buffer v1View;
        v1View.Data = mVerifyCbV1.data();
        v1View.DataSize = mVerifyCbV1.size();
        Buffer v2View;
        v2View.Data = mVerifyCbV2.data();
        v2View.DataSize = mVerifyCbV2.size();
        ctx->writeBuffer(mVerifyCbSrc.get(), v1View, true, 0u);
        ctx->copyBuffer(mVerifyCbSrc.get(), mVerifyCb.get(), 0u, mVerifyCbV1.size(), 0u);
        mHCbV1 = ctx->map(mVerifyCb.get(), 16u, 48u);
        ctx->writeBuffer(mVerifyCbSrc.get(), v2View, true, 0u);
        ctx->copyBuffer(mVerifyCbSrc.get(), mVerifyCb.get(), 0u, mVerifyCbV2.size(), 0u);
        mHCbV2 = ctx->map(mVerifyCb.get(), 128u, 0u);

        mHVbSlice = ctx->map(mVerifyVb.get(), 5u, 29u);
        mHVbTail  = ctx->map(mVerifyVb.get(), 51u, 0u);
        mHIbSlice = ctx->map(mVerifyIb.get(), 8u, 24u);

        if (!mNegTestsDone)
        {
            bool neg = true;
            neg &= !ctx->map(mVerifyNoReadVb.get(), 0u, 16u).isValid();
            neg &= !ctx->map(mVerifyVb.get(), 70u, 8u).isValid();

            // 提前消费检查：
            // - Metal / Vulkan 等显式提交命令缓冲的后端在 endRender 前 unmap 必须返回 T3D_ERR_FAIL 并清空 dst；
            // - D3D11 / GL4 / GLES3 采用即时上下文，允许同步冲刷消费并返回有效数据；
            // 两种情况下该票据均已被消费，onPostRender 再次 unmap 须返回 T3D_ERR_INVALID_PARAM 并清空 dst。
            mHEarlyNeg = ctx->map(mVerifyVb.get(), 0u, 16u);
            neg &= mHEarlyNeg.isValid();
            if (mHEarlyNeg.isValid())
            {
                RHIRendererPtr activeRenderer = T3D_AGENT.getActiveRHIRenderer();
                const bool requiresExplicitSubmit = (activeRenderer != nullptr)
                    && (activeRenderer->getName() == RHIRenderer::METAL
                        || activeRenderer->getName() == RHIRenderer::VULKAN);

                Buffer sentinel = makeSentinelBuffer();
                const TResult rEarly = ctx->unmap(mHEarlyNeg, sentinel);
                if (requiresExplicitSubmit)
                {
                    neg &= (rEarly == T3D_ERR_FAIL) && (sentinel.Data == nullptr) && (sentinel.DataSize == 0u);
                }
                else
                {
                    const bool syncOk = (rEarly == T3D_OK)
                        && (sentinel.Data != nullptr) && (sentinel.DataSize == 16u)
                        && (std::memcmp(sentinel.Data, mVerifyVbData.data(), 16u) == 0);
                    const bool rejectOk = (rEarly == T3D_ERR_FAIL)
                        && (sentinel.Data == nullptr) && (sentinel.DataSize == 0u);
                    neg &= (syncOk || rejectOk);
                }
                sentinel.release();
            }

            if (neg)
            {
                ++mStatus.totalPass;
            }
            else
            {
                mStatus.negOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: [FAIL] in-frame negative readback checks failed !");
            }
        }
    }

    // =========================================================================
    // Pass 4（主窗口）：渲染顶部状态灯带 + 2x2 实时可视化四象限
    // =========================================================================
    if (T3D_FAILED(ctx->setRenderTarget(mWindowRT.get())))
    {
        return;
    }
    ctx->setViewport(fullVP);
    ctx->clearColor(ColorRGBA(0.05f, 0.06f, 0.09f, 1.0f));

    ctx->setVertexDeclaration(mSolidDecl.get());
    ctx->setVertexShader(mShaders.solidVS.get());

    // 4.1 顶部总状态横条与 6 枚独立状态灯
    ctx->setPixelShader(mShaders.solidPS.get());
    const bool allGreen = mReadbackSupported && mStatus.allOk();
    writeCB(6, allGreen ? 0.14f : 0.90f, allGreen ? 0.78f : 0.18f, allGreen ? 0.36f : 0.18f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[6] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    bindVB(ctx, mStatusBarVB.get());
    ctx->render(6, 0);

    const bool ledFlags[6] = {
        mReadbackSupported && mStatus.fullOk,
        mReadbackSupported && mStatus.roiOk,
        mReadbackSupported && mStatus.snapOk,
        mReadbackSupported && mStatus.msaaOk,
        mReadbackSupported && mStatus.linearOk,
        mReadbackSupported && mStatus.negOk,
    };
    for (uint32_t i = 0; i < 6u; ++i)
    {
        const uint32_t cbIdx = 7u + i;
        writeCB(cbIdx,
            ledFlags[i] ? 0.18f : 0.95f,
            ledFlags[i] ? 0.90f : 0.20f,
            ledFlags[i] ? 0.42f : 0.20f,
            1.0f);
        ConstantBuffers cbs { mCBs[cbIdx] };
        ctx->setVSConstantBuffers(0, cbs);
        bindVB(ctx, mLedVBs[i].get());
        ctx->render(6, 0);
    }

    // 4.2 象限分隔细线
    writeCB(13, 0.24f, 0.29f, 0.40f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[13] };
        ctx->setVSConstantBuffers(0, cbs);
    }
    for (uint32_t i = 0; i < 4u; ++i)
    {
        bindVB(ctx, mBorderVBs[i].get());
        ctx->render(6, 0);
    }

    // 4.3 采样显示四象限（6 个纹理子视口）
    ctx->setPixelShader(mShaders.sample2DPS.get());
    writeCB(14, 1.0f, 1.0f, 1.0f, 1.0f);
    {
        ConstantBuffers cbs { mCBs[14] };
        ctx->setVSConstantBuffers(0, cbs);
    }

    auto drawTexQuad = [&](PixelBuffer *pb, VertexBuffer *vb, SamplerState *samp) {
        if (pb == nullptr || vb == nullptr) return;
        PixelBuffers pbs { pb };
        TextureSubresources subs { makeSub(0u, 1u, 0u, 1u) };
        ctx->setPSPixelBuffers(0, pbs, subs);
        Samplers samps { samp };
        ctx->setPSSamplers(0, samps);
        bindVB(ctx, vb);
        ctx->render(6, 0);
    };

    drawTexQuad(mLiveRT->getPixelBuffer(), mQ1VB.get(),      mPointSampler.get());
    drawTexQuad(mDispMirror.get(),         mQ2VB.get(),      mPointSampler.get());
    drawTexQuad(mDispSnap1.get(),          mQ3LeftVB.get(),  mLinearSampler.get());
    drawTexQuad(mDispSnap2.get(),          mQ3RightVB.get(), mLinearSampler.get());
    drawTexQuad(mDispRoi.get(),            mQ4LeftVB.get(),  mPointSampler.get());
    drawTexQuad(mDispMsaa.get(),           mQ4RightVB.get(), mPointSampler.get());

    {
        PixelBuffers unbind { nullptr };
        ctx->setPSPixelBuffers(0, unbind);
    }

    ++mRenderedFrames;
}

//------------------------------------------------------------------------------

void ReadbackApp::onPostRender()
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

    if (mReadbackSupported)
    {
        // =====================================================================
        // 1. 消费 Q1 整帧非对齐 RT 读回 (257x193) + 四角锚点验证 + CPU Sobel 加工
        // =====================================================================
        bool fullFrameOk = false;
        Buffer fullBuf;
        if (mHFull.isValid() && ctx->unmap(mHFull, fullBuf) == T3D_OK
            && fullBuf.Data != nullptr && fullBuf.DataSize == static_cast<size_t>(kLiveW) * kLiveH * 4u)
        {
            mLatestLiveCpu.assign(fullBuf.Data, fullBuf.Data + fullBuf.DataSize);
            if (mIsOpenGL)
            {
                flipRowsRGBA(mLatestLiveCpu, kLiveW, kLiveH);
            }

            // 校验四角锚点色块（验证上下未翻转、非对齐行步距去填充精确、RGBA 通道一致）
            auto pxAt = [&](uint32_t x, uint32_t y) -> const uint8_t * {
                return &mLatestLiveCpu[(static_cast<size_t>(y) * kLiveW + x) * 4u];
            };
            const bool tlRed   = colorNear(pxAt(8u, 8u),                   235u,  46u,  46u, 12);
            const bool trGreen = colorNear(pxAt(kLiveW - 9u, 8u),           46u, 235u,  66u, 12);
            const bool blBlue  = colorNear(pxAt(8u, kLiveH - 9u),           46u, 115u, 245u, 12);
            const bool brYel   = colorNear(pxAt(kLiveW - 9u, kLiveH - 9u), 245u, 219u,  41u, 12);
            fullFrameOk = tlRed && trGreen && blBlue && brYel;

            if (mEffectMode == CpuEffectMode::kSplitSobel)
            {
                applyCpuSobel(mLatestLiveCpu, mLatestMirrorCpu, kLiveW, kLiveH, kLiveW / 2u);
            }
            else if (mEffectMode == CpuEffectMode::kFullSobel)
            {
                applyCpuSobel(mLatestLiveCpu, mLatestMirrorCpu, kLiveW, kLiveH, 1u);
            }
            else
            {
                mLatestMirrorCpu = mLatestLiveCpu;
            }

            // 叠加 CPU 准星（对齐 ROI 中心）与角标状态灯
            drawCrosshairRGBA(mLatestMirrorCpu, kLiveW, kLiveH,
                mRecordedRoiX + kRoiW / 2u, mRecordedRoiY + kRoiH / 2u, 12u, 255u, 255u, 255u);
            drawBorderRGBA(mLatestMirrorCpu, kLiveW, kLiveH, 2u,
                fullFrameOk ? 45u : 245u, fullFrameOk ? 230u : 50u, fullFrameOk ? 110u : 50u);
            drawStatusDotRGBA(mLatestMirrorCpu, kLiveW, kLiveH, 14u, 14u, 6u, fullFrameOk);

            ctx->updateTexture(mDispMirror.get(), 0u, 0u,
                TextureBox { 0u, 0u, 0u, kLiveW, kLiveH, 1u },
                mLatestMirrorCpu.data(), kLiveW * 4u, 0u);
        }
        fullBuf.release();
        mStatus.fullOk &= fullFrameOk;
        fullFrameOk ? ++mStatus.totalPass : ++mStatus.totalFail;

        // =====================================================================
        // 2. 消费局部 ROI 读回 (96x72)，与整帧对应子矩形逐字节 100% 精确比对
        // =====================================================================
        bool roiOk = false;
        Buffer roiBuf;
        if (mHRoi.isValid() && ctx->unmap(mHRoi, roiBuf) == T3D_OK
            && roiBuf.Data != nullptr && roiBuf.DataSize == static_cast<size_t>(kRoiW) * kRoiH * 4u)
        {
            mLatestRoiCpu.assign(roiBuf.Data, roiBuf.Data + roiBuf.DataSize);
            if (mIsOpenGL)
            {
                flipRowsRGBA(mLatestRoiCpu, kRoiW, kRoiH);
            }
            size_t mismatches = 0;
            if (mLatestLiveCpu.size() == static_cast<size_t>(kLiveW) * kLiveH * 4u)
            {
                for (uint32_t y = 0; y < kRoiH; ++y)
                {
                    const uint8_t *expRow = &mLatestLiveCpu[
                        (static_cast<size_t>(mRecordedRoiY + y) * kLiveW + mRecordedRoiX) * 4u];
                    const uint8_t *gotRow = &mLatestRoiCpu[static_cast<size_t>(y) * kRoiW * 4u];
                    if (std::memcmp(expRow, gotRow, static_cast<size_t>(kRoiW) * 4u) != 0)
                    {
                        ++mismatches;
                    }
                }
                roiOk = (mismatches == 0u);
            }
            drawCrosshairRGBA(mLatestRoiCpu, kRoiW, kRoiH, kRoiW / 2u, kRoiH / 2u, 8u, 255u, 255u, 255u);
            drawBorderRGBA(mLatestRoiCpu, kRoiW, kRoiH, 2u, 35u, 240u, 245u);
            ctx->updateTexture(mDispRoi.get(), 0u, 0u,
                TextureBox { 0u, 0u, 0u, kRoiW, kRoiH, 1u },
                mLatestRoiCpu.data(), kRoiW * 4u, 0u);
        }
        roiBuf.release();
        mStatus.roiOk &= roiOk;
        roiOk ? ++mStatus.totalPass : ++mStatus.totalFail;

        // =====================================================================
        // 3. 逆序消费同一 RT 的两次快照（先 Snap #2，再 Snap #1），校验互不污染
        // =====================================================================
        bool snapOk = false;
        Buffer s2Buf;
        Buffer s1Buf;
        const bool s2Ret = mHSnap2.isValid() && ctx->unmap(mHSnap2, s2Buf) == T3D_OK
            && s2Buf.Data != nullptr && s2Buf.DataSize == static_cast<size_t>(kSnapW) * kSnapH * 4u;
        const bool s1Ret = mHSnap1.isValid() && ctx->unmap(mHSnap1, s1Buf) == T3D_OK
            && s1Buf.Data != nullptr && s1Buf.DataSize == static_cast<size_t>(kSnapW) * kSnapH * 4u;
        if (s1Ret && s2Ret)
        {
            mLatestSnap1Cpu.assign(s1Buf.Data, s1Buf.Data + s1Buf.DataSize);
            mLatestSnap2Cpu.assign(s2Buf.Data, s2Buf.Data + s2Buf.DataSize);
            if (mIsOpenGL)
            {
                flipRowsRGBA(mLatestSnap1Cpu, kSnapW, kSnapH);
                flipRowsRGBA(mLatestSnap2Cpu, kSnapW, kSnapH);
            }

            // 角落背景色：Snap#1 应为暖珊瑚红 (194,56,41)，Snap#2 应为深青蓝 (20,112,158)
            const bool bg1Ok = colorNear(&mLatestSnap1Cpu[0], 194u, 56u, 41u, 10);
            const bool bg2Ok = colorNear(&mLatestSnap2Cpu[0], 20u, 112u, 158u, 10);
            // 中心图案：Snap#1 亮金星 (255,224,51)，Snap#2 亮品红菱形 (255,64,217)
            const size_t centerOff = (static_cast<size_t>(kSnapH / 2u) * kSnapW + (kSnapW / 2u)) * 4u;
            const bool fg1Ok = (mLatestSnap1Cpu[centerOff + 0] > 210u && mLatestSnap1Cpu[centerOff + 1] > 180u);
            const bool fg2Ok = (mLatestSnap2Cpu[centerOff + 0] > 200u && mLatestSnap2Cpu[centerOff + 2] > 150u);
            snapOk = bg1Ok && bg2Ok && fg1Ok && fg2Ok;

            drawBorderRGBA(mLatestSnap1Cpu, kSnapW, kSnapH, 2u, 250u, 165u, 75u);
            drawBorderRGBA(mLatestSnap2Cpu, kSnapW, kSnapH, 2u, 70u, 210u, 250u);
            ctx->updateTexture(mDispSnap1.get(), 0u, 0u,
                TextureBox { 0u, 0u, 0u, kSnapW, kSnapH, 1u },
                mLatestSnap1Cpu.data(), kSnapW * 4u, 0u);
            ctx->updateTexture(mDispSnap2.get(), 0u, 0u,
                TextureBox { 0u, 0u, 0u, kSnapW, kSnapH, 1u },
                mLatestSnap2Cpu.data(), kSnapW * 4u, 0u);
        }
        s2Buf.release();
        s1Buf.release();
        mStatus.snapOk &= snapOk;
        snapOk ? ++mStatus.totalPass : ++mStatus.totalFail;

        // =====================================================================
        // 4. 消费 MSAA 4x Resolve 读回，验证背景、前景及斜边抗锯齿过渡像素
        // =====================================================================
        bool msaaOk = false;
        Buffer msaaBuf;
        if (mHMsaa.isValid() && ctx->unmap(mHMsaa, msaaBuf) == T3D_OK
            && msaaBuf.Data != nullptr && msaaBuf.DataSize == static_cast<size_t>(kMsaaW) * kMsaaH * 4u)
        {
            mLatestMsaaCpu.assign(msaaBuf.Data, msaaBuf.Data + msaaBuf.DataSize);
            if (mIsOpenGL)
            {
                flipRowsRGBA(mLatestMsaaCpu, kMsaaW, kMsaaH);
            }
            const bool bgOk = colorNear(&mLatestMsaaCpu[0], 41u, 18u, 61u, 10);
            uint32_t brightCount = 0;
            uint32_t aaBlendCount = 0;
            for (size_t i = 0; i < mLatestMsaaCpu.size(); i += 4u)
            {
                const uint8_t r = mLatestMsaaCpu[i + 0];
                const uint8_t g = mLatestMsaaCpu[i + 1];
                if (r > 230u && g > 230u)
                {
                    ++brightCount;
                }
                else if (r > 60u && r < 225u && g > 30u && g < 225u)
                {
                    ++aaBlendCount;
                }
            }
            msaaOk = bgOk && (brightCount > 100u) && (aaBlendCount > 20u);

            drawBorderRGBA(mLatestMsaaCpu, kMsaaW, kMsaaH, 2u, 230u, 95u, 250u);
            ctx->updateTexture(mDispMsaa.get(), 0u, 0u,
                TextureBox { 0u, 0u, 0u, kMsaaW, kMsaaH, 1u },
                mLatestMsaaCpu.data(), kMsaaW * 4u, 0u);
        }
        msaaBuf.release();
        mStatus.msaaOk &= msaaOk;
        msaaOk ? ++mStatus.totalPass : ++mStatus.totalFail;

        // =====================================================================
        // 5. 消费线性缓冲读回（非对齐 VB、IB、动态 CB V1/V2 版本隔离）
        // =====================================================================
        auto checkLinear = [&](ReadbackHandle h, const uint8_t *exp, size_t len) -> bool {
            Buffer b;
            const bool ok = h.isValid() && ctx->unmap(h, b) == T3D_OK
                && b.Data != nullptr && b.DataSize == len
                && std::memcmp(b.Data, exp, len) == 0;
            b.release();
            return ok;
        };

        const bool linOk =
            checkLinear(mHVbSlice, mVerifyVbData.data() + 5u, 29u)
            && checkLinear(mHVbTail, mVerifyVbData.data() + 51u, 26u)
            && checkLinear(mHIbSlice, mVerifyIbData.data() + 8u, 24u)
            && checkLinear(mHCbV1, mVerifyCbV1.data() + 16u, 48u)
            && checkLinear(mHCbV2, mVerifyCbV2.data() + 128u, 128u);
        mStatus.linearOk &= linOk;
        linOk ? ++mStatus.totalPass : ++mStatus.totalFail;

        // 首帧完成重复/过期票据负例验证
        if (!mNegTestsDone)
        {
            Buffer dupDst = makeSentinelBuffer();
            const TResult rDup = ctx->unmap(mHVbSlice, dupDst);
            const bool dupOk = (rDup == T3D_ERR_INVALID_PARAM)
                && (dupDst.Data == nullptr) && (dupDst.DataSize == 0u);
            dupDst.release();

            Buffer expDst = makeSentinelBuffer();
            const TResult rExp = ctx->unmap(mHEarlyNeg, expDst);
            const bool expOk = (rExp == T3D_ERR_INVALID_PARAM)
                && (expDst.Data == nullptr) && (expDst.DataSize == 0u);
            expDst.release();

            if (dupOk && expOk)
            {
                ++mStatus.totalPass;
            }
            else
            {
                mStatus.negOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP, "ReadbackApp: [FAIL] duplicate/expired handle check failed !");
            }
            mNegTestsDone = true;
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(now - mLastTitleUpdateTime).count() >= 0.35
        || (mMaxFrames > 0u && mRenderedFrames >= mMaxFrames))
    {
        mLastTitleUpdateTime = now;
        updateWindowTitle();
    }
}

//------------------------------------------------------------------------------

void ReadbackApp::updateWindowTitle()
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (rw == nullptr)
    {
        return;
    }

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rendererName = (renderer != nullptr) ? renderer->getName().c_str() : "RHI";
    const char *effectName =
        (mEffectMode == CpuEffectMode::kSplitSobel) ? "SplitSobel"
        : (mEffectMode == CpuEffectMode::kFullSobel) ? "FullSobel" : "RawCross";

    char titleBuf[512];
    snprintf(titleBuf, sizeof(titleBuf),
        "%s [%s] | %s | F#%u | Full:%s ROI(%u,%u):%s Snap1/2:%s MSAA4x:%s Lin:%s Neg:%s | %s | [Space/Arrows/A/I/ESC]",
        TINY3D_SAMPLE_NAME,
        rendererName,
        (mReadbackSupported && mStatus.allOk()) ? "ALL PASS" : (mReadbackSupported ? "FAIL" : "UNSUPPORTED"),
        mRenderedFrames,
        mStatus.fullOk ? "OK" : "ERR",
        mRecordedRoiX, mRecordedRoiY,
        mStatus.roiOk ? "OK" : "ERR",
        mStatus.snapOk ? "OK" : "ERR",
        mStatus.msaaOk ? "OK" : "ERR",
        mStatus.linearOk ? "OK" : "ERR",
        mStatus.negOk ? "OK" : "ERR",
        effectName);
    mBaseWindowTitle = titleBuf;
    mTitleInitialized = true;
    const FPSStats &stats = T3D_AGENT.getFPSStats();
    if (stats.sampleCount > 0)
    {
        char fullTitle[576];
        snprintf(fullTitle, sizeof(fullTitle),
            "%s | FPS: %.1f (Avg: %.1f, Max: %.1f, Min: %.1f)",
            titleBuf,
            T3D_AGENT.getCurrentFPS(),
            T3D_AGENT.getAverageFPS(),
            T3D_AGENT.getMaxFPS(),
            T3D_AGENT.getMinFPS());
        rw->setTitle(fullTitle);
    }
    else
    {
        rw->setTitle(titleBuf);
    }
}

//------------------------------------------------------------------------------

bool ReadbackApp::dumpCompositePPM(const String &path) const
{
    if (path.empty() || mLatestLiveCpu.empty() || mLatestMirrorCpu.empty()
        || mLatestSnap1Cpu.empty() || mLatestSnap2Cpu.empty()
        || mLatestRoiCpu.empty() || mLatestMsaaCpu.empty())
    {
        return false;
    }

    constexpr uint32_t kW = 960u;
    constexpr uint32_t kH = 620u;
    std::vector<uint8_t> canvas(static_cast<size_t>(kW) * kH * 3u, 14u);

    // 顶部状态栏 + 6 枚分项 LED
    const bool allOk = mReadbackSupported && mStatus.allOk();
    fillRectRGB(canvas, kW, kH, 16u, 12u, 650u, 22u,
        allOk ? 36u : 230u, allOk ? 198u : 46u, allOk ? 92u : 46u);
    const bool leds[6] = { mStatus.fullOk, mStatus.roiOk, mStatus.snapOk, mStatus.msaaOk, mStatus.linearOk, mStatus.negOk };
    for (uint32_t i = 0; i < 6u; ++i)
    {
        fillRectRGB(canvas, kW, kH, 684u + i * 44u, 12u, 34u, 22u,
            leds[i] ? 46u : 240u, leds[i] ? 230u : 50u, leds[i] ? 108u : 50u);
    }

    // 2x2 象限拼图
    blitNearestRGBA(canvas, kW, kH, mLatestLiveCpu,   kLiveW, kLiveH,  16u,  48u, 456u, 272u);
    blitNearestRGBA(canvas, kW, kH, mLatestMirrorCpu, kLiveW, kLiveH, 488u,  48u, 456u, 272u);
    blitNearestRGBA(canvas, kW, kH, mLatestSnap1Cpu,  kSnapW, kSnapH,  16u, 336u, 222u, 268u);
    blitNearestRGBA(canvas, kW, kH, mLatestSnap2Cpu,  kSnapW, kSnapH, 250u, 336u, 222u, 268u);
    blitNearestRGBA(canvas, kW, kH, mLatestRoiCpu,    kRoiW,  kRoiH,  488u, 336u, 222u, 268u);
    blitNearestRGBA(canvas, kW, kH, mLatestMsaaCpu,   kMsaaW, kMsaaH, 722u, 336u, 222u, 268u);

    FILE *fp = std::fopen(path.c_str(), "wb");
    if (fp == nullptr)
    {
        return false;
    }
    std::fprintf(fp, "P6\n%u %u\n255\n", kW, kH);
    const size_t written = std::fwrite(canvas.data(), 1u, canvas.size(), fp);
    std::fclose(fp);
    return written == canvas.size();
}

//------------------------------------------------------------------------------

void ReadbackApp::applicationWillTerminate()
{
    if (mReady && mReadbackSupported)
    {
        if (!mDumpPpmPath.empty())
        {
            if (dumpCompositePPM(mDumpPpmPath))
            {
                T3D_LOG_INFO(LOG_TAG_APP, "ReadbackApp: exported composite verification image -> %s",
                    mDumpPpmPath.c_str());
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_APP, "ReadbackApp: failed to export composite PPM -> %s",
                    mDumpPpmPath.c_str());
            }
        }

        const bool allOk = mStatus.allOk() && (mStatus.totalFail == 0u) && (mStatus.totalPass > 0u);
        T3D_LOG_INFO(LOG_TAG_APP,
            "ReadbackApp : SUMMARY -> %s (frames=%u, pass=%llu, fail=%llu | Full=%d ROI=%d Snap=%d MSAA=%d Linear=%d Neg=%d)",
            allOk ? "ALL PASS" : "FAILED",
            mRenderedFrames,
            static_cast<unsigned long long>(mStatus.totalPass),
            static_cast<unsigned long long>(mStatus.totalFail),
            mStatus.fullOk ? 1 : 0,
            mStatus.roiOk ? 1 : 0,
            mStatus.snapOk ? 1 : 0,
            mStatus.msaaOk ? 1 : 0,
            mStatus.linearOk ? 1 : 0,
            mStatus.negOk ? 1 : 0);
        mExitCode = allOk ? T3D_OK : T3D_ERR_FAIL;
    }

    mReady = false;
    releaseResources();
}
