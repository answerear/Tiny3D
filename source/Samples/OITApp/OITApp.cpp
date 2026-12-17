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

#include "OITApp.h"
#include "OITBehaviour.h"
#include "RHI/T3DRHIContext.h"
#include "RHI/T3DRHICapabilities.h"
#include "Render/T3DBlendState.h"

#include <cmath>
#include <cstring>


using namespace Tiny3D;

OITApp theApp;

namespace
{
    float halfToFloat(uint16_t h)
    {
        const uint32_t sign = (static_cast<uint32_t>(h & 0x8000u)) << 16;
        const uint32_t exp = (h >> 10) & 0x1Fu;
        const uint32_t mant = h & 0x03FFu;
        uint32_t bits = 0;
        if (exp == 0)
        {
            if (mant == 0)
            {
                bits = sign;
            }
            else
            {
                uint32_t e = 127 - 14;
                uint32_t m = mant;
                while ((m & 0x0400u) == 0)
                {
                    m <<= 1;
                    --e;
                }
                m &= 0x03FFu;
                bits = sign | (e << 23) | (m << 13);
            }
        }
        else if (exp == 31)
        {
            bits = sign | 0x7F800000u | (mant << 13);
        }
        else
        {
            bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
        }
        float out = 0.0f;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
    }

    uint8_t normToU8(float v)
    {
        const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        return static_cast<uint8_t>(std::lround(clamped * 255.0f));
    }

    bool verifyUniformRGBA8(const Buffer &buf, uint32_t w, uint32_t h, const ColorRGBA &expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint8_t exp[4] = {
            normToU8(expected.red()), normToU8(expected.green()),
            normToU8(expected.blue()), normToU8(expected.alpha())
        };
        for (uint32_t i = 0; i < w * h; ++i)
        {
            const uint8_t *px = buf.Data + static_cast<size_t>(i) * 4u;
            for (int c = 0; c < 4; ++c)
            {
                const int diff = std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c]));
                if (diff > 1)
                {
                    ++outMismatches;
                    break;
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyUniformRGBA16F(const Buffer &buf, uint32_t w, uint32_t h, const ColorRGBA &expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 8u)
            return false;

        const float exp[4] = { expected.red(), expected.green(), expected.blue(), expected.alpha() };
        const uint16_t *px16 = reinterpret_cast<const uint16_t *>(buf.Data);
        for (uint32_t i = 0; i < w * h; ++i)
        {
            for (int c = 0; c < 4; ++c)
            {
                const float v = halfToFloat(px16[i * 4u + c]);
                if (std::fabs(v - exp[c]) > 0.01f)
                {
                    ++outMismatches;
                    break;
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyUniformR32U(const Buffer &buf, uint32_t w, uint32_t h, uint32_t expected,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint32_t *px = reinterpret_cast<const uint32_t *>(buf.Data);
        for (uint32_t i = 0; i < w * h; ++i)
        {
            if (px[i] != expected)
            {
                ++outMismatches;
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectRGBA8(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint8_t expIn[4] = {
            normToU8(inside.red()), normToU8(inside.green()),
            normToU8(inside.blue()), normToU8(inside.alpha())
        };
        const uint8_t expOut[4] = {
            normToU8(outside.red()), normToU8(outside.green()),
            normToU8(outside.blue()), normToU8(outside.alpha())
        };

        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const uint8_t *exp = in ? expIn : expOut;
                const uint8_t *px = buf.Data + (static_cast<size_t>(y) * w + x) * 4u;
                for (int c = 0; c < 4; ++c)
                {
                    if (std::abs(static_cast<int>(px[c]) - static_cast<int>(exp[c])) > 1)
                    {
                        ++outMismatches;
                        break;
                    }
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectRGBA16F(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, const ColorRGBA &inside, const ColorRGBA &outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 8u)
            return false;

        const float expIn[4] = { inside.red(), inside.green(), inside.blue(), inside.alpha() };
        const float expOut[4] = { outside.red(), outside.green(), outside.blue(), outside.alpha() };
        const uint16_t *px16 = reinterpret_cast<const uint16_t *>(buf.Data);

        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const float *exp = in ? expIn : expOut;
                const size_t base = (static_cast<size_t>(y) * w + x) * 4u;
                for (int c = 0; c < 4; ++c)
                {
                    if (std::fabs(halfToFloat(px16[base + c]) - exp[c]) > 0.01f)
                    {
                        ++outMismatches;
                        break;
                    }
                }
            }
        }
        return outMismatches == 0;
    }

    bool verifyRectR32U(const Buffer &buf, uint32_t w, uint32_t h,
        const ClearRect &rect, uint32_t inside, uint32_t outside,
        uint32_t &outMismatches)
    {
        outMismatches = 0;
        if (buf.Data == nullptr || buf.DataSize < static_cast<size_t>(w) * h * 4u)
            return false;

        const uint32_t *px = reinterpret_cast<const uint32_t *>(buf.Data);
        for (uint32_t y = 0; y < h; ++y)
        {
            for (uint32_t x = 0; x < w; ++x)
            {
                const bool in = (static_cast<int32_t>(x) >= rect.x
                    && static_cast<int32_t>(x) < rect.x + static_cast<int32_t>(rect.width)
                    && static_cast<int32_t>(y) >= rect.y
                    && static_cast<int32_t>(y) < rect.y + static_cast<int32_t>(rect.height));
                const uint32_t exp = in ? inside : outside;
                if (px[static_cast<size_t>(y) * w + x] != exp)
                {
                    ++outMismatches;
                }
            }
        }
        return outMismatches == 0;
    }
}

//------------------------------------------------------------------------------

void OITApp::ClearColorSelfCheck::releaseResources()
{
    mrtTarget = nullptr;
    mip1Target = nullptr;
    depthOnlyTarget = nullptr;
    maskedBlend = nullptr;

    auto unloadTex = [](RenderTexturePtr &tex)
    {
        if (tex != nullptr)
        {
            T3D_TEXTURE_MGR.unload(tex);
            tex = nullptr;
        }
    };
    unloadTex(rtRGBA8);
    unloadTex(rtRGBA16F);
    unloadTex(rtR32U);
    unloadTex(rtMip);
    unloadTex(rtDepth);
}

//------------------------------------------------------------------------------

OITApp::OITApp()
{
}

OITApp::~OITApp()
{
}

TResult OITApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    ScenePtr scene = T3D_SCENE_MGR.createScene("OIT");
    scene->init();
    T3D_SCENE_MGR.setCurrentScene(scene);

    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    RenderTargetPtr rt = RenderTarget::create(rw);

    GameObjectPtr go = GameObject::create("Camera");
    Transform3DPtr xform = go->addComponent<Transform3D>();
    scene->getRootTransform()->addChild(xform);

    CameraPtr camera = go->addComponent<Camera>();
    camera->setOrder(0);
    Viewport vp {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    camera->setViewport(vp);
    camera->setClearColor(ColorRGB(0.02f, 0.02f, 0.025f));
    camera->setRenderTarget(rt);
    camera->setProjectionType(Camera::Projection::kPerspective);
    camera->setFovY(Radian(Math::PI / 3.0f));
    Real as = Real(rw->getDescriptor().Width) / Real(rw->getDescriptor().Height);
    camera->setAspectRatio(as);
    // The path passes 0.4 m from the display case glass
    camera->setNearPlaneDistance(0.05f);
    camera->setFarPlaneDistance(40.0f);
    camera->lookAt(Vector3(-6.5f, 1.7f, -4.5f), Vector3(-1.0f, 1.6f, 3.0f), Vector3::UP);

    // The behaviour moves the camera along the bar every frame
    go->addComponent<OITBehaviour>();

    return T3D_OK;
}

//------------------------------------------------------------------------------

void OITApp::onRender()
{
    ++mClearCheck.frameCount;
    if (mClearCheck.enqueued || mClearCheck.completed || mClearCheck.frameCount < 2u)
    {
        return;
    }

    enqueueClearColorSelfCheck();
}

//------------------------------------------------------------------------------

void OITApp::onPostRender()
{
    if (!mClearCheck.enqueued || mClearCheck.completed)
    {
        return;
    }

    verifyClearColorSelfCheck();
    mClearCheck.releaseResources();
    mClearCheck.completed = true;
}

//------------------------------------------------------------------------------

void OITApp::enqueueClearColorSelfCheck()
{
    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx == nullptr)
    {
        mClearCheck.completed = true;
        return;
    }

    const RHICapabilities &caps = ctx->getCapabilities();
    if (!caps.supportsReadback)
    {
        T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor self-check skipped : backend does not support readback.");
        mClearCheck.completed = true;
        return;
    }

    auto recordCheck = [this](const char *label, bool ok)
    {
        if (ok)
        {
            ++mClearCheck.passCount;
            T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor [PASS] %s", label);
        }
        else
        {
            ++mClearCheck.failCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "G-16 ClearColor [FAIL] %s", label);
        }
    };

    const uint32_t kSize = 16u;
    mClearCheck.rtRGBA8 = T3D_TEXTURE_MGR.createRenderTexture("G16-RGBA8", kSize, kSize,
        PixelFormat::E_PF_R8G8B8A8, 1, 1, 0, false, kCPURead);
    mClearCheck.rtRGBA16F = T3D_TEXTURE_MGR.createRenderTexture("G16-RGBA16F", kSize, kSize,
        PixelFormat::E_PF_R16G16B16A16_FLOAT, 1, 1, 0, false, kCPURead);
    mClearCheck.rtR32U = T3D_TEXTURE_MGR.createRenderTexture("G16-R32U", kSize, kSize,
        PixelFormat::E_PF_R32_UINT, 1, 1, 0, false, kCPURead);
    mClearCheck.rtMip = T3D_TEXTURE_MGR.createRenderTexture("G16-Mip", kSize, kSize,
        PixelFormat::E_PF_R8G8B8A8, 2, 1, 0, false, kCPURead);
    mClearCheck.rtDepth = T3D_TEXTURE_MGR.createRenderTexture("G16-Depth", kSize, kSize,
        PixelFormat::E_PF_D24_UNORM_S8_UINT, 1, 1, 0, false, kCPUNone);

    if (mClearCheck.rtRGBA8 == nullptr || mClearCheck.rtRGBA16F == nullptr
        || mClearCheck.rtR32U == nullptr || mClearCheck.rtMip == nullptr || mClearCheck.rtDepth == nullptr)
    {
        recordCheck("create test render textures", false);
        mClearCheck.releaseResources();
        mClearCheck.completed = true;
        return;
    }

    RenderTextures mrtColors;
    mrtColors.push_back(mClearCheck.rtRGBA8);
    mrtColors.push_back(mClearCheck.rtRGBA16F);
    mrtColors.push_back(mClearCheck.rtR32U);
    mClearCheck.mrtTarget = RenderTarget::create(mrtColors, mClearCheck.rtDepth);
    mClearCheck.mip1Target = RenderTarget::create(mClearCheck.rtMip, TextureSubresource::mip(1),
        nullptr, TextureSubresource{});
    mClearCheck.depthOnlyTarget = RenderTarget::create(static_cast<RenderTexture *>(nullptr), mClearCheck.rtDepth);

    BlendDesc maskDesc;
    maskDesc.IndependentBlendEnable = true;
    maskDesc.RenderTargetStates[0].ColorMask = kWriteMaskNone;
    maskDesc.RenderTargetStates[1].ColorMask = kWriteMaskRed;
    maskDesc.RenderTargetStates[2].ColorMask = kWriteMaskNone;
    mClearCheck.maskedBlend = T3D_RENDER_STATE_MGR.loadBlendState(maskDesc);

    const ReadbackRegion fullRegion{0, 0, Vector3::ZERO, Vector3::ZERO};
    const ReadbackRegion mip1Region{1, 0, Vector3::ZERO, Vector3::ZERO};

    // 1) Whole-target clearColor(ColorRGBA) with alpha == 0.0f
    ctx->setRenderTarget(mClearCheck.mrtTarget);
    ctx->clearColor(ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));
    mClearCheck.rbAllRGBA8 = ctx->map(mClearCheck.rtRGBA8->getPixelBuffer(), fullRegion);
    mClearCheck.rbAllRGBA16F = ctx->map(mClearCheck.rtRGBA16F->getPixelBuffer(), fullRegion);

    // 2) Per-attachment clearColor(index, ColorRGBA) with distinct RGBA + HDR negative + UINT
    ctx->clearColor(ColorRGBA(1.0f, 0.0f, 0.0f, 1.0f));
    ctx->clearColor(0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
    ctx->clearColor(1, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f));
    ctx->clearColor(2, ColorRGBA(12345.0f, 0.0f, 0.0f, 0.0f));
    mClearCheck.rbPerAttach0 = ctx->map(mClearCheck.rtRGBA8->getPixelBuffer(), fullRegion);
    mClearCheck.rbPerAttach1 = ctx->map(mClearCheck.rtRGBA16F->getPixelBuffer(), fullRegion);
    mClearCheck.rbPerAttach2 = ctx->map(mClearCheck.rtR32U->getPixelBuffer(), fullRegion);

    // 3) Batch ColorArray clear under IndependentBlend ColorMask = 0 + active scissor
    if (mClearCheck.maskedBlend != nullptr)
    {
        ctx->setBlendState(mClearCheck.maskedBlend);
    }
    ctx->setScissorRect(0, 0, 2, 2);
    const ColorArray batchColors = {
        ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f),
        ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f),
        ColorRGBA(42.0f, 0.0f, 0.0f, 0.0f)
    };
    ctx->clearColor(batchColors);
    mClearCheck.rbArray0 = ctx->map(mClearCheck.rtRGBA8->getPixelBuffer(), fullRegion);
    mClearCheck.rbArray1 = ctx->map(mClearCheck.rtRGBA16F->getPixelBuffer(), fullRegion);
    mClearCheck.rbArray2 = ctx->map(mClearCheck.rtR32U->getPixelBuffer(), fullRegion);

    // 4) Partial ColorArray clear (only RT0 and RT1; RT2 must stay 42u)
    const ColorArray partialColors = {
        ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f),
        ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f)
    };
    ctx->clearColor(partialColors);
    mClearCheck.rbPartial0 = ctx->map(mClearCheck.rtRGBA8->getPixelBuffer(), fullRegion);
    mClearCheck.rbPartial1 = ctx->map(mClearCheck.rtRGBA16F->getPixelBuffer(), fullRegion);
    mClearCheck.rbPartial2 = ctx->map(mClearCheck.rtR32U->getPixelBuffer(), fullRegion);

    // 5) Optional clearColorRect on RGBA8, RGBA16F, R32_UINT, and mip 1 subresource
    if (caps.supportsClearColorRect)
    {
        mClearCheck.testedRect = true;
        ctx->clearColor(0, ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f));
        ctx->clearColorRect(0, ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ClearRect{4, 2, 8, 6});
        mClearCheck.rbRectRGBA8 = ctx->map(mClearCheck.rtRGBA8->getPixelBuffer(), fullRegion);

        ctx->clearColor(1, ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f));
        ctx->clearColorRect(1, ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ClearRect{2, 4, 6, 5});
        mClearCheck.rbRectRGBA16F = ctx->map(mClearCheck.rtRGBA16F->getPixelBuffer(), fullRegion);

        ctx->clearColor(2, ColorRGBA(7.0f, 0.0f, 0.0f, 0.0f));
        ctx->clearColorRect(2, ColorRGBA(999.0f, 0.0f, 0.0f, 0.0f), ClearRect{3, 3, 5, 4});
        mClearCheck.rbRectR32U = ctx->map(mClearCheck.rtR32U->getPixelBuffer(), fullRegion);

        ctx->setRenderTarget(mClearCheck.mip1Target);
        ctx->clearColor(0, ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f));
        ctx->clearColorRect(0, ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ClearRect{2, 1, 10, 4});
        mClearCheck.rbRectMip1 = ctx->map(mClearCheck.rtMip->getPixelBuffer(), mip1Region);
        ctx->setRenderTarget(mClearCheck.mrtTarget);
    }
    else
    {
        ++mClearCheck.skipCount;
        T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor [SKIP] clearColorRect (supportsClearColorRect == false)");
    }

    // 6) Negative contracts
    recordCheck("reject out-of-range attachmentIndex (3 on 3-RT MRT)",
        ctx->clearColor(3, ColorRGBA::WHITE) == T3D_ERR_OUT_OF_BOUND);
    recordCheck("reject oversized ColorArray (4 on 3-RT MRT)",
        ctx->clearColor(ColorArray(4, ColorRGBA::WHITE)) == T3D_ERR_OUT_OF_BOUND);
    if (caps.supportsClearColorRect)
    {
        recordCheck("reject clearColorRect out-of-range attachmentIndex",
            ctx->clearColorRect(3, ColorRGBA::WHITE, ClearRect{0, 0, 4, 4}) == T3D_ERR_OUT_OF_BOUND);
        recordCheck("reject clearColorRect negative origin",
            ctx->clearColorRect(0, ColorRGBA::WHITE, ClearRect{-1, 0, 4, 4}) == T3D_ERR_INVALID_PARAM);
        recordCheck("accept clearColorRect empty rect as no-op",
            ctx->clearColorRect(0, ColorRGBA::WHITE, ClearRect{0, 0, 0, 4}) == T3D_OK);
    }

    ctx->setRenderTarget(mClearCheck.depthOnlyTarget);
    recordCheck("depth-only RT clearColor(color) is no-op T3D_OK",
        ctx->clearColor(ColorRGBA::BLACK) == T3D_OK);
    recordCheck("depth-only RT clearColor(0, color) returns T3D_ERR_OUT_OF_BOUND",
        ctx->clearColor(0, ColorRGBA::BLACK) == T3D_ERR_OUT_OF_BOUND);

    ctx->reset();
    mClearCheck.enqueued = true;
}

//------------------------------------------------------------------------------

void OITApp::verifyClearColorSelfCheck()
{
    RHIContext *ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx == nullptr)
        return;

    auto recordCheck = [this](const char *label, bool ok, uint32_t mismatches = 0)
    {
        if (ok)
        {
            ++mClearCheck.passCount;
            T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor [PASS] %s (mismatched=%u)", label, mismatches);
        }
        else
        {
            ++mClearCheck.failCount;
            T3D_LOG_ERROR(LOG_TAG_APP, "G-16 ClearColor [FAIL] %s (mismatched=%u)", label, mismatches);
        }
    };

    const uint32_t kSize = 16u;
    Buffer dst;
    uint32_t mismatches = 0;

    auto checkRGBA8 = [&](const char *label, ReadbackHandle handle, const ColorRGBA &expected)
    {
        dst.release();
        const bool ok = T3D_SUCCEEDED(ctx->unmap(handle, dst))
            && verifyUniformRGBA8(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };
    auto checkRGBA16F = [&](const char *label, ReadbackHandle handle, const ColorRGBA &expected)
    {
        dst.release();
        const bool ok = T3D_SUCCEEDED(ctx->unmap(handle, dst))
            && verifyUniformRGBA16F(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };
    auto checkR32U = [&](const char *label, ReadbackHandle handle, uint32_t expected)
    {
        dst.release();
        const bool ok = T3D_SUCCEEDED(ctx->unmap(handle, dst))
            && verifyUniformR32U(dst, kSize, kSize, expected, mismatches);
        recordCheck(label, ok, mismatches);
    };

    checkRGBA8("whole-target clearColor(RGBA) RT0 RGBA8 alpha=0",
        mClearCheck.rbAllRGBA8, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));
    checkRGBA16F("whole-target clearColor(RGBA) RT1 RGBA16F alpha=0",
        mClearCheck.rbAllRGBA16F, ColorRGBA(0.25f, 0.50f, 0.75f, 0.0f));

    checkRGBA8("per-attachment clearColor(0) RGBA8 transparent black",
        mClearCheck.rbPerAttach0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
    checkRGBA16F("per-attachment clearColor(1) RGBA16F HDR negative + alpha=0.25",
        mClearCheck.rbPerAttach1, ColorRGBA(2.5f, -1.25f, 0.5f, 0.25f));
    checkR32U("per-attachment clearColor(2) R32_UINT = 12345",
        mClearCheck.rbPerAttach2, 12345u);

    checkRGBA8("ColorArray batch clear RT0 under ColorMask=0 + scissor",
        mClearCheck.rbArray0, ColorRGBA(0.2f, 0.4f, 0.6f, 0.25f));
    checkRGBA16F("ColorArray batch clear RT1 under ColorMask=R + scissor",
        mClearCheck.rbArray1, ColorRGBA(-0.5f, 3.0f, 0.0f, 0.75f));
    checkR32U("ColorArray batch clear RT2 R32_UINT = 42",
        mClearCheck.rbArray2, 42u);

    checkRGBA8("partial ColorArray clear RT0 updated",
        mClearCheck.rbPartial0, ColorRGBA(0.8f, 0.1f, 0.2f, 0.5f));
    checkRGBA16F("partial ColorArray clear RT1 updated",
        mClearCheck.rbPartial1, ColorRGBA(0.125f, 0.25f, 0.5f, 0.0f));
    checkR32U("partial ColorArray clear RT2 preserved = 42",
        mClearCheck.rbPartial2, 42u);

    if (mClearCheck.testedRect)
    {
        dst.release();
        bool ok = T3D_SUCCEEDED(ctx->unmap(mClearCheck.rbRectRGBA8, dst))
            && verifyRectRGBA8(dst, kSize, kSize, ClearRect{4, 2, 8, 6},
                ColorRGBA(1.0f, 0.5f, 0.0f, 0.5f), ColorRGBA(0.0f, 0.0f, 1.0f, 0.0f), mismatches);
        recordCheck("clearColorRect RT0 RGBA8 [4,2,8,6] with alpha", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(ctx->unmap(mClearCheck.rbRectRGBA16F, dst))
            && verifyRectRGBA16F(dst, kSize, kSize, ClearRect{2, 4, 6, 5},
                ColorRGBA(1.5f, -0.5f, 0.25f, 0.0f), ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f), mismatches);
        recordCheck("clearColorRect RT1 RGBA16F [2,4,6,5]", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(ctx->unmap(mClearCheck.rbRectR32U, dst))
            && verifyRectR32U(dst, kSize, kSize, ClearRect{3, 3, 5, 4},
                999u, 7u, mismatches);
        recordCheck("clearColorRect RT2 R32_UINT [3,3,5,4]", ok, mismatches);

        dst.release();
        ok = T3D_SUCCEEDED(ctx->unmap(mClearCheck.rbRectMip1, dst))
            && verifyRectRGBA8(dst, 8u, 8u, ClearRect{2, 1, 6, 4},
                ColorRGBA(1.0f, 0.0f, 1.0f, 0.75f), ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f), mismatches);
        recordCheck("clearColorRect mip1 8x8 clipped [2,1,10,4] -> [2,1,6,4]", ok, mismatches);
    }

    dst.release();
    T3D_LOG_INFO(LOG_TAG_APP, "G-16 ClearColor self-check summary -> PASS=%u, FAIL=%u, SKIP=%u",
        mClearCheck.passCount, mClearCheck.failCount, mClearCheck.skipCount);
    T3D_ASSERT(mClearCheck.failCount == 0u);
}

//------------------------------------------------------------------------------

void OITApp::applicationWillTerminate()
{
    mClearCheck.releaseResources();
}
