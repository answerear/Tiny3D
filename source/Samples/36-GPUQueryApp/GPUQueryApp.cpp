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

#include "GPUQueryApp.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

using namespace Tiny3D;

GPUQueryApp theApp;

namespace
{
    struct PosUVColorVertex
    {
        float pos[3];
        float uv[2];
        float color[4];
    };

    struct RGBColor
    {
        uint8_t r;
        uint8_t g;
        uint8_t b;
    };

    // -------------------------------------------------------------------------
    // 极简 5x7 位图字体（跨平台纯矩形渲染，无需 RmlUi / 外部字库）
    // -------------------------------------------------------------------------
    const uint8_t *lookupGlyph5x7(char ch)
    {
        static const uint8_t kSpace[7] = { 0, 0, 0, 0, 0, 0, 0 };
        static const uint8_t k0[7] = { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E };
        static const uint8_t k1[7] = { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E };
        static const uint8_t k2[7] = { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F };
        static const uint8_t k3[7] = { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E };
        static const uint8_t k4[7] = { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 };
        static const uint8_t k5[7] = { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E };
        static const uint8_t k6[7] = { 0x0E, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x0E };
        static const uint8_t k7[7] = { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 };
        static const uint8_t k8[7] = { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E };
        static const uint8_t k9[7] = { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E };
        static const uint8_t kA[7] = { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 };
        static const uint8_t kB[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E };
        static const uint8_t kC[7] = { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E };
        static const uint8_t kD[7] = { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C };
        static const uint8_t kE[7] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F };
        static const uint8_t kF[7] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 };
        static const uint8_t kG[7] = { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0E };
        static const uint8_t kH[7] = { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 };
        static const uint8_t kI[7] = { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E };
        static const uint8_t kJ[7] = { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C };
        static const uint8_t kK[7] = { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 };
        static const uint8_t kL[7] = { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F };
        static const uint8_t kM[7] = { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 };
        static const uint8_t kN[7] = { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 };
        static const uint8_t kO[7] = { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
        static const uint8_t kP[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 };
        static const uint8_t kQ[7] = { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D };
        static const uint8_t kR[7] = { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 };
        static const uint8_t kS[7] = { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E };
        static const uint8_t kT[7] = { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };
        static const uint8_t kU[7] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
        static const uint8_t kV[7] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 };
        static const uint8_t kW[7] = { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 };
        static const uint8_t kX[7] = { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 };
        static const uint8_t kY[7] = { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 };
        static const uint8_t kZ[7] = { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F };
        static const uint8_t kColon[7]  = { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 };
        static const uint8_t kDot[7]    = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C };
        static const uint8_t kDash[7]   = { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 };
        static const uint8_t kSlash[7]  = { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 };
        static const uint8_t kLBrk[7]   = { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E };
        static const uint8_t kRBrk[7]   = { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E };
        static const uint8_t kPipe[7]   = { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };
        static const uint8_t kEq[7]     = { 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00 };
        static const uint8_t kPlus[7]   = { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 };
        static const uint8_t kHash[7]   = { 0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00 };
        static const uint8_t kLParen[7] = { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 };
        static const uint8_t kRParen[7] = { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 };

        const char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        switch (u)
        {
        case '0': return k0; case '1': return k1; case '2': return k2; case '3': return k3;
        case '4': return k4; case '5': return k5; case '6': return k6; case '7': return k7;
        case '8': return k8; case '9': return k9;
        case 'A': return kA; case 'B': return kB; case 'C': return kC; case 'D': return kD;
        case 'E': return kE; case 'F': return kF; case 'G': return kG; case 'H': return kH;
        case 'I': return kI; case 'J': return kJ; case 'K': return kK; case 'L': return kL;
        case 'M': return kM; case 'N': return kN; case 'O': return kO; case 'P': return kP;
        case 'Q': return kQ; case 'R': return kR; case 'S': return kS; case 'T': return kT;
        case 'U': return kU; case 'V': return kV; case 'W': return kW; case 'X': return kX;
        case 'Y': return kY; case 'Z': return kZ;
        case ':': return kColon;  case '.': return kDot;   case '-': return kDash;
        case '/': return kSlash;  case '[': return kLBrk;  case ']': return kRBrk;
        case '|': return kPipe;   case '=': return kEq;    case '+': return kPlus;
        case '#': return kHash;   case '(': return kLParen; case ')': return kRParen;
        default:  return kSpace;
        }
    }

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

    VertexBufferPtr makeScenePixelQuadVB(float px0, float py0, float px1, float py1,
        uint32_t sceneW, uint32_t sceneH, float z,
        float r, float g, float b, float a = 1.0f)
    {
        const float x0 = (px0 / static_cast<float>(sceneW)) * 2.0f - 1.0f;
        const float x1 = (px1 / static_cast<float>(sceneW)) * 2.0f - 1.0f;
        const float y0 = 1.0f - (py1 / static_cast<float>(sceneH)) * 2.0f;
        const float y1 = 1.0f - (py0 / static_cast<float>(sceneH)) * 2.0f;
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

    VertexBufferPtr makeScenePixelBorderVB(float px0, float py0, float px1, float py1,
        float thickness, uint32_t sceneW, uint32_t sceneH, float z,
        float r, float g, float b, float a = 1.0f)
    {
        std::vector<PosUVColorVertex> verts;
        verts.reserve(24);
        auto pushRect = [&](float ax0, float ay0, float ax1, float ay1)
        {
            const float x0 = (ax0 / static_cast<float>(sceneW)) * 2.0f - 1.0f;
            const float x1 = (ax1 / static_cast<float>(sceneW)) * 2.0f - 1.0f;
            const float y0 = 1.0f - (ay1 / static_cast<float>(sceneH)) * 2.0f;
            const float y1 = 1.0f - (ay0 / static_cast<float>(sceneH)) * 2.0f;
            verts.push_back({ { x0, y1, z }, { 0.0f, 0.0f }, { r, g, b, a } });
            verts.push_back({ { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } });
            verts.push_back({ { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } });
            verts.push_back({ { x1, y1, z }, { 1.0f, 0.0f }, { r, g, b, a } });
            verts.push_back({ { x1, y0, z }, { 1.0f, 1.0f }, { r, g, b, a } });
            verts.push_back({ { x0, y0, z }, { 0.0f, 1.0f }, { r, g, b, a } });
        };
        pushRect(px0, py0, px1, py0 + thickness);
        pushRect(px0, py1 - thickness, px1, py1);
        pushRect(px0, py0, px0 + thickness, py1);
        pushRect(px1 - thickness, py0, px1, py1);
        return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), static_cast<uint32_t>(verts.size()),
            makeOwnedBuffer(verts.data(), verts.size() * sizeof(PosUVColorVertex)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    VertexBufferPtr makeCanvasRectVB(float x0, float y0, float w, float h,
        uint32_t canvasW, uint32_t canvasH)
    {
        const float nx0 = (x0 / static_cast<float>(canvasW)) * 2.0f - 1.0f;
        const float nx1 = ((x0 + w) / static_cast<float>(canvasW)) * 2.0f - 1.0f;
        const float ny0 = 1.0f - ((y0 + h) / static_cast<float>(canvasH)) * 2.0f;
        const float ny1 = 1.0f - (y0 / static_cast<float>(canvasH)) * 2.0f;
        const PosUVColorVertex verts[6] = {
            { { nx0, ny1, 0.5f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { nx1, ny1, 0.5f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { nx0, ny0, 0.5f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { nx1, ny1, 0.5f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { nx1, ny0, 0.5f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
            { { nx0, ny0, 0.5f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
        };
        return T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
            sizeof(PosUVColorVertex), 6,
            makeOwnedBuffer(verts, sizeof(verts)),
            MemoryType::kVRAM, Usage::kStatic, kCPUNone);
    }

    // -------------------------------------------------------------------------
    // 统一 2D 仪表盘绘图上下文：同时支持向 GPU 顶点数组与 CPU RGB PPM 缓冲区绘制
    // -------------------------------------------------------------------------
    struct HudDrawer
    {
        uint32_t canvasW {960u};
        uint32_t canvasH {600u};
        std::vector<PosUVColorVertex> *gpuVerts {nullptr};
        std::vector<uint8_t>          *cpuRgb   {nullptr};

        void fillRect(float x, float y, float w, float h, RGBColor col)
        {
            if (w <= 0.0f || h <= 0.0f)
            {
                return;
            }
            if (gpuVerts != nullptr)
            {
                const float nx0 = (x / static_cast<float>(canvasW)) * 2.0f - 1.0f;
                const float nx1 = ((x + w) / static_cast<float>(canvasW)) * 2.0f - 1.0f;
                const float ny0 = 1.0f - ((y + h) / static_cast<float>(canvasH)) * 2.0f;
                const float ny1 = 1.0f - (y / static_cast<float>(canvasH)) * 2.0f;
                const float r = static_cast<float>(col.r) / 255.0f;
                const float g = static_cast<float>(col.g) / 255.0f;
                const float b = static_cast<float>(col.b) / 255.0f;
                gpuVerts->push_back({ { nx0, ny1, 0.5f }, { 0.0f, 0.0f }, { r, g, b, 1.0f } });
                gpuVerts->push_back({ { nx1, ny1, 0.5f }, { 1.0f, 0.0f }, { r, g, b, 1.0f } });
                gpuVerts->push_back({ { nx0, ny0, 0.5f }, { 0.0f, 1.0f }, { r, g, b, 1.0f } });
                gpuVerts->push_back({ { nx1, ny1, 0.5f }, { 1.0f, 0.0f }, { r, g, b, 1.0f } });
                gpuVerts->push_back({ { nx1, ny0, 0.5f }, { 1.0f, 1.0f }, { r, g, b, 1.0f } });
                gpuVerts->push_back({ { nx0, ny0, 0.5f }, { 0.0f, 1.0f }, { r, g, b, 1.0f } });
            }
            if (cpuRgb != nullptr)
            {
                const int32_t ix0 = std::max<int32_t>(0, static_cast<int32_t>(std::floor(x)));
                const int32_t iy0 = std::max<int32_t>(0, static_cast<int32_t>(std::floor(y)));
                const int32_t ix1 = std::min<int32_t>(static_cast<int32_t>(canvasW), static_cast<int32_t>(std::ceil(x + w)));
                const int32_t iy1 = std::min<int32_t>(static_cast<int32_t>(canvasH), static_cast<int32_t>(std::ceil(y + h)));
                for (int32_t py = iy0; py < iy1; ++py)
                {
                    uint8_t *row = cpuRgb->data() + (static_cast<size_t>(py) * canvasW + static_cast<size_t>(ix0)) * 3u;
                    for (int32_t px = ix0; px < ix1; ++px)
                    {
                        row[0] = col.r;
                        row[1] = col.g;
                        row[2] = col.b;
                        row += 3;
                    }
                }
            }
        }

        void strokeRect(float x, float y, float w, float h, float t, RGBColor col)
        {
            fillRect(x, y, w, t, col);
            fillRect(x, y + h - t, w, t, col);
            fillRect(x, y, t, h, col);
            fillRect(x + w - t, y, t, h, col);
        }

        void drawText(float x, float y, float scale, const char *text, RGBColor col)
        {
            if (text == nullptr)
            {
                return;
            }
            float cursorX = x;
            for (const char *p = text; *p != '\0'; ++p)
            {
                const uint8_t *glyph = lookupGlyph5x7(*p);
                for (int row = 0; row < 7; ++row)
                {
                    const uint8_t bits = glyph[row];
                    for (int colBit = 0; colBit < 5; ++colBit)
                    {
                        if ((bits & (1u << (4 - colBit))) != 0u)
                        {
                            fillRect(cursorX + static_cast<float>(colBit) * scale,
                                y + static_cast<float>(row) * scale,
                                scale, scale, col);
                        }
                    }
                }
                cursorX += 6.0f * scale;
            }
        }
    };

    void blitNearestRGBA(std::vector<uint8_t> &dstRgb, uint32_t dstW, uint32_t dstH,
        const std::vector<uint8_t> &srcRgba, uint32_t srcW, uint32_t srcH,
        uint32_t dx, uint32_t dy, uint32_t dw, uint32_t dh)
    {
        if (srcRgba.size() < static_cast<size_t>(srcW) * srcH * 4u)
        {
            return;
        }
        for (uint32_t y = 0; y < dh; ++y)
        {
            const uint32_t py = dy + y;
            if (py >= dstH)
            {
                continue;
            }
            const uint32_t sy = std::min(srcH - 1u, (y * srcH) / std::max(dh, 1u));
            for (uint32_t x = 0; x < dw; ++x)
            {
                const uint32_t px = dx + x;
                if (px >= dstW)
                {
                    continue;
                }
                const uint32_t sx = std::min(srcW - 1u, (x * srcW) / std::max(dw, 1u));
                const uint8_t *s = srcRgba.data() + (static_cast<size_t>(sy) * srcW + sx) * 4u;
                uint8_t *d = dstRgb.data() + (static_cast<size_t>(py) * dstW + px) * 3u;
                d[0] = s[0];
                d[1] = s[1];
                d[2] = s[2];
            }
        }
    }

    TextureSubresource makeSub0()
    {
        TextureSubresource sub;
        sub.mipLevel = 0;
        sub.mipCount = 1;
        sub.firstSlice = 0;
        sub.sliceCount = 1;
        return sub;
    }

    void bindVB(RHIContext *ctx, VertexBuffer *vb)
    {
        VertexBuffers vbs { vb };
        VertexStrides strides { sizeof(PosUVColorVertex) };
        VertexOffsets offsets { 0u };
        ctx->setVertexBuffers(0, vbs, strides, offsets);
    }

    void writeCB(RHIContext *ctx, ConstantBuffer *cb,
        float r, float g, float b, float a,
        float workIters = 0.0f, float timeSec = 0.0f,
        float offsetX = 0.0f, float offsetY = 0.0f)
    {
        struct alignas(16) LocalCB
        {
            float tint[4];
            float params[4];
        } payload {
            { r, g, b, a },
            { workIters, timeSec, offsetX, offsetY }
        };
        Buffer slice;
        slice.DataSize = sizeof(payload);
        slice.Data = reinterpret_cast<uint8_t *>(&payload);
        ctx->writeBuffer(cb, slice, true, 0);
    }

    bool withinTolerance(uint64_t actual, uint64_t expected, uint64_t tol)
    {
        return (actual + tol >= expected) && (actual <= expected + tol);
    }

    // 统一仪表盘布局构建函数（GPU 渲染与 PPM 导出完全共用）
    struct DashboardSnapshot
    {
        const char *rendererName {"RHI"};
        bool supportsOcc {false};
        bool supportsBin {false};
        bool supportsTs  {false};
        bool allOk       {false};
        bool occOk       {false};
        bool binOk       {false};
        bool dynOk       {false};
        bool ringOk      {false};
        bool tsOk        {false};
        bool negOk       {false};
        uint32_t frameIdx    {0};
        uint32_t heavyLayers {12};
        float    targetDX    {24.0f};
        uint64_t occA        {0};
        uint64_t occB        {0};
        uint64_t occC        {0};
        uint64_t occD        {0};
        uint64_t occZero     {0};
        uint64_t binA        {0};
        uint64_t binB        {0};
        uint64_t binC        {0};
        uint64_t binD        {0};
        double   lightMs     {0.0};
        double   heavyMs     {0.0};
        const float *histOccD    {nullptr};
        const float *histLightMs {nullptr};
        const float *histHeavyMs {nullptr};
        uint32_t histHead    {0};
        uint32_t histCount   {0};
        uint32_t histLen     {120};
    };

    void drawDashboardPanels(HudDrawer &hud, const DashboardSnapshot &s, bool drawSceneBackdrop)
    {
        const RGBColor kBg         { 15,  19,  28 };
        const RGBColor kPanelBg    { 24,  30,  43 };
        const RGBColor kPanelEdge  { 52,  65,  88 };
        const RGBColor kTextWhite  { 235, 240, 248 };
        const RGBColor kTextMuted  { 152, 166, 189 };
        const RGBColor kPassGreen  { 38,  196, 102 };
        const RGBColor kFailRed    { 232,  64,  64 };
        const RGBColor kColA       { 56,  214, 128 };
        const RGBColor kColB       { 240,  94,  76 };
        const RGBColor kColC       { 246, 198,  64 };
        const RGBColor kColD       { 56,  210, 240 };
        const RGBColor kColZero    { 130, 142, 164 };
        const RGBColor kColLightTs { 72,  188, 248 };
        const RGBColor kColHeavyTs { 248, 128,  56 };

        // 整屏底色
        hud.fillRect(0, 0, static_cast<float>(hud.canvasW), static_cast<float>(hud.canvasH), kBg);

        // 1. 顶部状态灯带
        const RGBColor statusCol = s.allOk ? kPassGreen : kFailRed;
        hud.fillRect(16, 12, 540, 30, statusCol);
        char banner[128] = { 0 };
        snprintf(banner, sizeof(banner) - 1, "GPU QUERY LAB [%s] | %s | F#%u",
            s.rendererName, s.allOk ? "ALL PASS" : "CHECK", s.frameIdx);
        hud.drawText(26, 20, 2.0f, banner, { 12, 16, 22 });

        const char *ledLabels[6] = { "OCC", "BIN", "DYN", "RNG", "TS", "NEG" };
        const bool  ledStates[6] = { s.occOk, s.binOk, s.dynOk, s.ringOk, s.tsOk, s.negOk };
        for (int i = 0; i < 6; ++i)
        {
            const float lx = 572.0f + static_cast<float>(i) * 62.0f;
            hud.fillRect(lx, 12, 54, 30, ledStates[i] ? kPassGreen : kFailRed);
            const float textW = static_cast<float>(std::strlen(ledLabels[i])) * 12.0f - 2.0f;
            hud.drawText(lx + (54.0f - textW) * 0.5f, 20.0f, 2.0f, ledLabels[i], { 12, 16, 22 });
        }

        // 2. 左侧单采样深度遮挡测试场景面板（外框与标题，实际场景纹理由外部贴入 28,90,420,420）
        hud.fillRect(16, 54, 444, 530, kPanelBg);
        hud.strokeRect(16, 54, 444, 530, 2, kPanelEdge);
        hud.drawText(28, 64, 2.0f, "OCCLUSION SCENE (256X256 1X)", kTextWhite);
        if (drawSceneBackdrop)
        {
            hud.fillRect(28, 90, 420, 420, { 18, 24, 36 });
        }
        hud.strokeRect(26, 88, 424, 424, 2, { 88, 108, 142 });

        // 左侧底部图例
        hud.fillRect(28, 524, 14, 14, kColA);
        hud.drawText(48, 525, 1.8f, "A:VISIBLE 4096", kTextWhite);
        hud.fillRect(236, 524, 14, 14, kColB);
        hud.drawText(256, 525, 1.8f, "B:HIDDEN 0", kTextWhite);

        hud.fillRect(28, 550, 14, 14, kColC);
        hud.drawText(48, 551, 1.8f, "C:PARTIAL 2048", kTextWhite);
        hud.fillRect(236, 550, 14, 14, kColD);
        char dLegend[48] = { 0 };
        snprintf(dLegend, sizeof(dLegend) - 1, "D:X=%u BIN=%u",
            static_cast<unsigned>(s.targetDX), static_cast<unsigned>(s.binD));
        hud.drawText(256, 551, 1.8f, dLegend, s.binD ? kColA : kFailRed);

        // 3. 右上模块：Counting 像素柱状图 + Binary 0/1 状态灯
        hud.fillRect(474, 54, 470, 186, kPanelBg);
        hud.strokeRect(474, 54, 470, 186, 2, kPanelEdge);
        hud.drawText(486, 64, 2.0f, "OCCLUSION COUNTING + BINARY", kTextWhite);
        hud.drawText(882, 66, 1.6f, "BIN", kTextMuted);

        struct BarRow
        {
            const char *name;
            uint64_t count;
            uint64_t maxVal;
            bool     hasBin;
            uint64_t binVal;
            RGBColor col;
        };
        const BarRow rows[5] = {
            { "A VIS", s.occA,    4096u, true,  s.binA, kColA },
            { "B OCC", s.occB,    4096u, true,  s.binB, kColB },
            { "C HLF", s.occC,    4096u, true,  s.binC, kColC },
            { "D DYN", s.occD,    4096u, true,  s.binD, kColD },
            { "ZERO ", s.occZero, 4096u, false, 0u,     kColZero },
        };
        for (int i = 0; i < 5; ++i)
        {
            const float ry = 92.0f + static_cast<float>(i) * 28.0f;
            hud.drawText(486.0f, ry + 4.0f, 1.8f, rows[i].name, kTextWhite);

            const float bx = 562.0f;
            const float bw = 210.0f;
            const float bh = 18.0f;
            hud.fillRect(bx, ry + 1.0f, bw, bh, { 14, 18, 26 });
            hud.strokeRect(bx, ry + 1.0f, bw, bh, 1.0f, { 46, 58, 78 });
            const float frac = std::min(1.0f, static_cast<float>(rows[i].count) / static_cast<float>(rows[i].maxVal));
            if (frac > 0.0f)
            {
                hud.fillRect(bx + 1.0f, ry + 2.0f, std::max(2.0f, (bw - 2.0f) * frac), bh - 2.0f, rows[i].col);
            }

            char valBuf[32] = { 0 };
            snprintf(valBuf, sizeof(valBuf) - 1, "%4llu PX", static_cast<unsigned long long>(rows[i].count));
            hud.drawText(780.0f, ry + 4.0f, 1.8f, valBuf, kTextWhite);

            if (rows[i].hasBin)
            {
                const bool on = (rows[i].binVal != 0u);
                hud.fillRect(884.0f, ry + 1.0f, 44.0f, bh, on ? kPassGreen : RGBColor { 56, 36, 40 });
                hud.strokeRect(884.0f, ry + 1.0f, 44.0f, bh, 1.0f, on ? RGBColor { 140, 250, 180 } : kFailRed);
                hud.drawText(901.0f, ry + 4.0f, 1.8f, on ? "1" : "0", on ? RGBColor { 10, 18, 12 } : kTextWhite);
            }
            else
            {
                hud.drawText(886.0f, ry + 4.0f, 1.8f, "N/A", kTextMuted);
            }
        }

        // 4. 右中模块：目标 D 120 帧实时样本波形图
        hud.fillRect(474, 252, 470, 142, kPanelBg);
        hud.strokeRect(474, 252, 470, 142, 2, kPanelEdge);
        hud.drawText(486, 262, 2.0f, "TARGET D SAMPLES (120F WAVE)", kTextWhite);

        const float gx = 488.0f;
        const float gy = 288.0f;
        const float gw = 442.0f;
        const float gh = 92.0f;
        hud.fillRect(gx, gy, gw, gh, { 14, 18, 26 });
        hud.strokeRect(gx, gy, gw, gh, 1.0f, { 50, 62, 82 });
        // 中线（50%）参考线
        hud.fillRect(gx + 1.0f, gy + gh * 0.5f, gw - 2.0f, 1.0f, { 34, 44, 60 });

        if (s.histOccD != nullptr && s.histCount > 0u)
        {
            const uint32_t n = s.histCount;
            const uint32_t start = (s.histHead + s.histLen - n) % s.histLen;
            const float step = (gw - 4.0f) / static_cast<float>(s.histLen);
            for (uint32_t i = 0; i < n; ++i)
            {
                const float val = s.histOccD[(start + i) % s.histLen];
                const float norm = std::min(1.0f, std::max(0.0f, val / 2500.0f));
                const float barH = norm * (gh - 6.0f);
                const float x = gx + 2.0f + static_cast<float>(s.histLen - n + i) * step;
                if (barH >= 1.0f)
                {
                    hud.fillRect(x, gy + gh - 2.0f - barH, std::max(1.5f, step - 0.5f), barH, { 32, 118, 152 });
                    hud.fillRect(x, gy + gh - 2.0f - barH, std::max(1.5f, step - 0.5f), 2.5f, kColD);
                }
                else
                {
                    hud.fillRect(x, gy + gh - 4.0f, std::max(1.5f, step - 0.5f), 2.0f, kFailRed);
                }
            }
        }

        // 5. 右下模块：GPU Timestamp Light vs Heavy 实时对比 + 历史曲线
        hud.fillRect(474, 406, 470, 178, kPanelBg);
        hud.strokeRect(474, 406, 470, 178, 2, kPanelEdge);
        char tsTitle[64] = { 0 };
        snprintf(tsTitle, sizeof(tsTitle) - 1, "GPU TIMESTAMP (HEAVY=%uX)", s.heavyLayers);
        hud.drawText(486, 416, 2.0f, tsTitle, kTextWhite);

        // 动态量程缩放
        double scaleMaxMs = std::max(0.25, std::max(s.lightMs, s.heavyMs) * 1.35);
        if (s.histHeavyMs != nullptr && s.histCount > 0u)
        {
            for (uint32_t i = 0; i < s.histCount; ++i)
            {
                const uint32_t idx = (s.histHead + s.histLen - s.histCount + i) % s.histLen;
                scaleMaxMs = std::max(scaleMaxMs, static_cast<double>(s.histHeavyMs[idx]) * 1.2);
            }
        }

        // Light / Heavy 两条对比柱
        const float tx = 556.0f;
        const float tw = 246.0f;
        const float th = 16.0f;

        hud.drawText(486, 444, 1.8f, "LIGHT", kColLightTs);
        hud.fillRect(tx, 442, tw, th, { 14, 18, 26 });
        hud.strokeRect(tx, 442, tw, th, 1.0f, { 46, 58, 78 });
        {
            const float f = std::min(1.0f, static_cast<float>(s.lightMs / scaleMaxMs));
            hud.fillRect(tx + 1.0f, 443.0f, std::max(2.0f, (tw - 2.0f) * f), th - 2.0f, kColLightTs);
            char buf[32] = { 0 };
            snprintf(buf, sizeof(buf) - 1, "%.3f MS", s.lightMs);
            hud.drawText(812.0f, 444.0f, 1.8f, buf, kTextWhite);
        }

        hud.drawText(486, 468, 1.8f, "HEAVY", kColHeavyTs);
        hud.fillRect(tx, 466, tw, th, { 14, 18, 26 });
        hud.strokeRect(tx, 466, tw, th, 1.0f, { 46, 58, 78 });
        {
            const float f = std::min(1.0f, static_cast<float>(s.heavyMs / scaleMaxMs));
            hud.fillRect(tx + 1.0f, 467.0f, std::max(2.0f, (tw - 2.0f) * f), th - 2.0f, kColHeavyTs);
            char buf[32] = { 0 };
            snprintf(buf, sizeof(buf) - 1, "%.3f MS", s.heavyMs);
            hud.drawText(812.0f, 468.0f, 1.8f, buf, kTextWhite);
        }

        // Timestamp 历史曲线区
        const float hgx = 488.0f;
        const float hgy = 492.0f;
        const float hgw = 442.0f;
        const float hgh = 78.0f;
        hud.fillRect(hgx, hgy, hgw, hgh, { 14, 18, 26 });
        hud.strokeRect(hgx, hgy, hgw, hgh, 1.0f, { 50, 62, 82 });
        if (s.histHeavyMs != nullptr && s.histLightMs != nullptr && s.histCount > 0u)
        {
            const uint32_t n = s.histCount;
            const uint32_t start = (s.histHead + s.histLen - n) % s.histLen;
            const float step = (hgw - 4.0f) / static_cast<float>(s.histLen);
            for (uint32_t i = 0; i < n; ++i)
            {
                const uint32_t idx = (start + i) % s.histLen;
                const float x = hgx + 2.0f + static_cast<float>(s.histLen - n + i) * step;
                const float hNorm = std::min(1.0f, static_cast<float>(s.histHeavyMs[idx] / scaleMaxMs));
                const float lNorm = std::min(1.0f, static_cast<float>(s.histLightMs[idx] / scaleMaxMs));
                const float hH = std::max(2.0f, hNorm * (hgh - 6.0f));
                const float lH = std::max(2.0f, lNorm * (hgh - 6.0f));
                hud.fillRect(x, hgy + hgh - 2.0f - hH, std::max(1.5f, step - 0.5f), hH, { 132, 64, 30 });
                hud.fillRect(x, hgy + hgh - 2.0f - hH, std::max(1.5f, step - 0.5f), 2.5f, kColHeavyTs);
                hud.fillRect(x, hgy + hgh - 2.0f - lH, std::max(1.5f, step - 0.5f), 2.5f, kColLightTs);
            }
        }
    }
}

//------------------------------------------------------------------------------

GPUQueryApp::GPUQueryApp()
{
    mLastFrameTime = std::chrono::steady_clock::now();
    mLastTitleUpdateTime = mLastFrameTime;
}

GPUQueryApp::~GPUQueryApp()
{
    releaseResources();
}

//------------------------------------------------------------------------------

void GPUQueryApp::parseArgs(int32_t argc, char *argv[])
{
    for (int32_t i = 1; i < argc; ++i)
    {
        if (argv[i] == nullptr)
        {
            continue;
        }
        const char *arg = argv[i];
        if (std::strncmp(arg, "--frames=", 9) == 0)
        {
            const int v = std::atoi(arg + 9);
            if (v > 0)
            {
                mMaxFrames = static_cast<uint32_t>(v);
            }
        }
        else if (std::strncmp(arg, "--dump-ppm=", 11) == 0)
        {
            mDumpPpmPath = String(arg + 11);
        }
        else if (std::strcmp(arg, "--paused") == 0)
        {
            mPaused = true;
        }
    }
}

//------------------------------------------------------------------------------

TResult GPUQueryApp::go(int32_t argc, char *argv[])
{
    parseArgs(argc, argv);
    const TResult ret = SampleWindowApp::go(argc, argv);
    return T3D_FAILED(ret) ? ret : mExitCode;
}

//------------------------------------------------------------------------------

TResult GPUQueryApp::applicationDidFinishLaunching(int32_t argc, char *argv[])
{
    TResult ret = SampleWindowApp::applicationDidFinishLaunching(argc, argv);
    if (T3D_FAILED(ret))
    {
        return ret;
    }

    if (!initResources())
    {
        T3D_LOG_ERROR(LOG_TAG_APP, "GPUQueryApp: initResources failed !");
        releaseResources();
        mExitCode = T3D_ERR_FAIL;
        return T3D_ERR_FAIL;
    }

    mReady = true;
    mLastFrameTime = std::chrono::steady_clock::now();
    mLastTitleUpdateTime = mLastFrameTime;
    updateWindowTitle();
    return T3D_OK;
}

//------------------------------------------------------------------------------

bool GPUQueryApp::initResources()
{
    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    if (ctx == nullptr || renderer == nullptr)
    {
        return false;
    }

    mWindowRT = RenderTarget::create(T3D_AGENT.getDefaultRenderWindow());
    if (mWindowRT == nullptr)
    {
        return false;
    }

    const RHICapabilities &caps = T3D_AGENT.getRenderCapabilities();
    mSupportsOcclusion = caps.supportsOcclusionQuery;
    mSupportsBinary    = caps.supportsBinaryOcclusionQuery;
    mSupportsTimestamp = caps.supportsTimestampQuery;
    mSupportsReadback  = caps.supportsReadback;

    T3D_LOG_INFO(LOG_TAG_APP,
        "GPUQueryApp [%s]: supportsOcclusion=%d supportsBinaryOcclusion=%d supportsTimestamp=%d supportsReadback=%d",
        renderer->getName().c_str(),
        mSupportsOcclusion ? 1 : 0,
        mSupportsBinary ? 1 : 0,
        mSupportsTimestamp ? 1 : 0,
        mSupportsReadback ? 1 : 0);

    if (!createGPUQueryShaders(mShaders))
    {
        return false;
    }

    // 顶点声明
    VertexAttributes attrs;
    attrs.emplace_back(0, 0,
        VertexAttribute::Type::E_VAT_FLOAT3, VertexAttribute::Semantic::E_VAS_POSITION, 0);
    attrs.emplace_back(0, static_cast<uint32_t>(sizeof(float) * 3),
        VertexAttribute::Type::E_VAT_FLOAT2, VertexAttribute::Semantic::E_VAS_TEXCOORD, 0);
    attrs.emplace_back(0, static_cast<uint32_t>(sizeof(float) * 5),
        VertexAttribute::Type::E_VAT_FLOAT4, VertexAttribute::Semantic::E_VAS_DIFFUSE, 0);
    mVertexDecl = T3D_RENDER_BUFFER_MGR.addVertexDeclaration(attrs, mShaders.solidVS.get());

    // 管线状态
    BlendDesc bd {};
    mBlend = T3D_RENDER_STATE_MGR.loadBlendState(bd);

    // 加法混合用于 Heavy Pass，避免 Apple Silicon TBDR 等架构的 HSR 隐藏面剔除吞掉多层全屏片元负载
    BlendDesc bdAdd {};
    bdAdd.RenderTargetStates[0].BlendEnable = true;
    bdAdd.RenderTargetStates[0].SrcBlend = BlendFactor::kOne;
    bdAdd.RenderTargetStates[0].DestBlend = BlendFactor::kOne;
    bdAdd.RenderTargetStates[0].BlendOp = BlendOperation::kAdd;
    bdAdd.RenderTargetStates[0].SrcBlendAlpha = BlendFactor::kOne;
    bdAdd.RenderTargetStates[0].DstBlendAlpha = BlendFactor::kZero;
    bdAdd.RenderTargetStates[0].BlendOpAlpha = BlendOperation::kAdd;
    bdAdd.RenderTargetStates[0].ColorMask = kWriteMaskAll;
    mBlendAdd = T3D_RENDER_STATE_MGR.loadBlendState(bdAdd);

    RasterizerDesc rd {};
    rd.CullMode = CullingMode::kNone;
    mRaster = T3D_RENDER_STATE_MGR.loadRasterizerState(rd);

    DepthStencilDesc dssOff {};
    dssOff.DepthTestEnable = false;
    dssOff.DepthWriteEnable = false;
    mDepthOff = T3D_RENDER_STATE_MGR.loadDepthStencilState(dssOff);

    DepthStencilDesc dssW {};
    dssW.DepthTestEnable = true;
    dssW.DepthWriteEnable = true;
    dssW.DepthFunc = CompareFunction::kLessEqual;
    mDepthWrite = T3D_RENDER_STATE_MGR.loadDepthStencilState(dssW);

    DepthStencilDesc dssT {};
    dssT.DepthTestEnable = true;
    dssT.DepthWriteEnable = false;
    dssT.DepthFunc = CompareFunction::kLessEqual;
    mDepthTestOnly = T3D_RENDER_STATE_MGR.loadDepthStencilState(dssT);

    SamplerDesc sd {};
    sd.MinFilter = FilterOptions::kPoint;
    sd.MagFilter = FilterOptions::kPoint;
    sd.MipFilter = FilterOptions::kNone;
    sd.AddressU = TextureAddressMode::kClamp;
    sd.AddressV = TextureAddressMode::kClamp;
    mPointSampler = T3D_RENDER_STATE_MGR.loadSamplerState(sd);

    // 常量缓冲池（避免同帧内多 draw 覆盖）
    // GL4 / GLES3 按 ConstantBuffer::getName() 与 GLSL uniform block 名匹配绑定，
    // 必须与着色器内的 `GPUQueryCB` 一致；loadConstantBuffer 每次生成独立 UUID 不会复用。
    QueryCB initCB { { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
    for (uint32_t i = 0; i < 16u; ++i)
    {
        char debugName[48] = { 0 };
        snprintf(debugName, sizeof(debugName) - 1, "GPUQueryCB_%u", i);
        mCBs[i] = T3D_RENDER_BUFFER_MGR.loadConstantBuffer(
            "GPUQueryCB", 0u, makeOwnedBuffer(&initCB, sizeof(initCB)),
            MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);
        if (mCBs[i] == nullptr)
        {
            return false;
        }
        mCBs[i]->setDebugName(debugName);
    }

    // 单采样深度遮挡测试离屏 RenderTarget (256x256 RGBA8 + D24S8)
    const uint32_t rtCpuAcc = mSupportsReadback ? kCPURead : kCPUNone;
    mSceneColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "GPUQuerySceneColorRT", kSceneW, kSceneH, PixelFormat::E_PF_R8G8B8A8,
        1u, 1u, 0u, false, rtCpuAcc);
    mSceneDepthRT = T3D_TEXTURE_MGR.createRenderTexture(
        "GPUQuerySceneDepthRT", kSceneW, kSceneH, PixelFormat::E_PF_D24_UNORM_S8_UINT,
        1u, 1u, 0u, false, kCPUNone);
    mSceneTarget = RenderTarget::create(mSceneColorRT, mSceneDepthRT);

    // GPU Timestamp 负载对比离屏目标 (512x512 RGBA8，使 Light vs Heavy 耗时拉开显著可观测差距)
    mWorkColorRT = T3D_TEXTURE_MGR.createRenderTexture(
        "GPUQueryWorkColorRT", 512u, 512u, PixelFormat::E_PF_R8G8B8A8,
        1u, 1u, 0u, false, kCPUNone);
    mWorkTarget = RenderTarget::create(mWorkColorRT);

    // 场景几何体（像素坐标系严格对应 256x256 单采样纹理）
    // 前景遮挡墙：x=[136..232], y=[16..240], z=0.25
    mVbWall = makeScenePixelQuadVB(136.0f, 16.0f, 232.0f, 240.0f, kSceneW, kSceneH,
        0.25f, 0.24f, 0.30f, 0.44f);
    // Target A（恒可见 64x64=4096px）：x=[24..88], y=[24..88], z=0.50
    mVbTargetA = makeScenePixelQuadVB(24.0f, 24.0f, 88.0f, 88.0f, kSceneW, kSceneH,
        0.50f, 0.22f, 0.84f, 0.50f);
    // Target B（恒全遮挡 64x64，在墙后 0px）：x=[152..216], y=[24..88], z=0.75
    mVbTargetB = makeScenePixelQuadVB(152.0f, 24.0f, 216.0f, 88.0f, kSceneW, kSceneH,
        0.75f, 0.94f, 0.37f, 0.30f);
    mVbTargetBOutline = makeScenePixelBorderVB(152.0f, 24.0f, 216.0f, 88.0f, 2.0f, kSceneW, kSceneH,
        0.10f, 0.94f, 0.37f, 0.30f);
    // Target C（恒半遮挡 64x64，左 32px 可见 = 2048px）：x=[104..168], y=[104..168], z=0.50
    mVbTargetC = makeScenePixelQuadVB(104.0f, 104.0f, 168.0f, 168.0f, kSceneW, kSceneH,
        0.50f, 0.96f, 0.78f, 0.25f);
    // Target D（动态 48x48，局部基准 x=[0..48], y=[184..232]，通过 CB offsetX 平移）
    mVbTargetD = makeScenePixelQuadVB(0.0f, 184.0f, 48.0f, 232.0f, kSceneW, kSceneH,
        0.50f, 0.22f, 0.82f, 0.94f);
    mVbTargetDOutline = makeScenePixelBorderVB(0.0f, 184.0f, 48.0f, 232.0f, 2.0f, kSceneW, kSceneH,
        0.10f, 1.0f, 1.0f, 1.0f);

    // 负载测试全屏矩形
    mVbWorkQuad = makeScenePixelQuadVB(0.0f, 0.0f, 256.0f, 256.0f, kSceneW, kSceneH,
        0.50f, 0.35f, 0.65f, 0.95f);

    // 仪表盘左侧场景纹理展示区（对应 960x600 网格的 x=28, y=90, w=420, h=420）
    mVbSceneBlit = makeCanvasRectVB(28.0f, 90.0f, 420.0f, 420.0f, kCanvasW, kCanvasH);

    // 动态 HUD 顶点缓冲（容纳全部矩形、柱状图、波形与 5x7 字体）
    mHudDynamicMaxVerts = 65536u;
    std::vector<PosUVColorVertex> zeroVerts(mHudDynamicMaxVerts);
    mVbHudDynamic = T3D_RENDER_BUFFER_MGR.loadVertexBuffer(
        sizeof(PosUVColorVertex), mHudDynamicMaxVerts,
        makeOwnedBuffer(zeroVerts.data(), zeroVerts.size() * sizeof(PosUVColorVertex)),
        MemoryType::kVRAM, Usage::kDynamic, kCPUWrite);

    // 创建跨帧 4-slot 环形查询池
    for (uint32_t i = 0; i < kRingSlots; ++i)
    {
        FrameQuerySlot &slot = mRing[i];
        if (mSupportsOcclusion)
        {
            slot.occA    = ctx->createQuery(QueryType::kOcclusion);
            slot.occB    = ctx->createQuery(QueryType::kOcclusion);
            slot.occC    = ctx->createQuery(QueryType::kOcclusion);
            slot.occD    = ctx->createQuery(QueryType::kOcclusion);
            slot.occZero = ctx->createQuery(QueryType::kOcclusion);
            if (slot.occA == nullptr || slot.occB == nullptr || slot.occC == nullptr
                || slot.occD == nullptr || slot.occZero == nullptr)
            {
                return false;
            }
        }
        if (mSupportsBinary)
        {
            slot.binA = ctx->createQuery(QueryType::kBinaryOcclusion);
            slot.binB = ctx->createQuery(QueryType::kBinaryOcclusion);
            slot.binC = ctx->createQuery(QueryType::kBinaryOcclusion);
            slot.binD = ctx->createQuery(QueryType::kBinaryOcclusion);
            if (slot.binA == nullptr || slot.binB == nullptr
                || slot.binC == nullptr || slot.binD == nullptr)
            {
                return false;
            }
        }
        if (mSupportsTimestamp)
        {
            slot.tsLightBegin = ctx->createQuery(QueryType::kTimestamp);
            slot.tsLightEnd   = ctx->createQuery(QueryType::kTimestamp);
            slot.tsHeavyBegin = ctx->createQuery(QueryType::kTimestamp);
            slot.tsHeavyEnd   = ctx->createQuery(QueryType::kTimestamp);
            if (slot.tsLightBegin == nullptr || slot.tsLightEnd == nullptr
                || slot.tsHeavyBegin == nullptr || slot.tsHeavyEnd == nullptr)
            {
                return false;
            }
        }
    }

    return mVertexDecl != nullptr && mBlend != nullptr && mRaster != nullptr
        && mDepthOff != nullptr && mDepthWrite != nullptr && mDepthTestOnly != nullptr
        && mPointSampler != nullptr && mSceneTarget != nullptr && mWorkTarget != nullptr
        && mVbWall != nullptr && mVbTargetA != nullptr && mVbTargetB != nullptr
        && mVbTargetC != nullptr && mVbTargetD != nullptr && mVbWorkQuad != nullptr
        && mVbSceneBlit != nullptr && mVbHudDynamic != nullptr;
}

//------------------------------------------------------------------------------

void GPUQueryApp::releaseResources()
{
    mSceneSnapHandle = ReadbackHandle {};
    for (auto &slot : mRing)
    {
        slot = FrameQuerySlot {};
    }
    mNextSlotIdx = 0u;
    mVbHudDynamic = nullptr;
    mVbSceneBlit = nullptr;
    mVbWorkQuad = nullptr;
    mVbTargetDOutline = nullptr;
    mVbTargetBOutline = nullptr;
    mVbTargetD = nullptr;
    mVbTargetC = nullptr;
    mVbTargetB = nullptr;
    mVbTargetA = nullptr;
    mVbWall = nullptr;
    for (auto &cb : mCBs)
    {
        cb = nullptr;
    }
    mWorkTarget = nullptr;
    mWorkColorRT = nullptr;
    mSceneTarget = nullptr;
    mSceneDepthRT = nullptr;
    mSceneColorRT = nullptr;
    mPointSampler = nullptr;
    mDepthTestOnly = nullptr;
    mDepthWrite = nullptr;
    mDepthOff = nullptr;
    mRaster = nullptr;
    mBlendAdd = nullptr;
    mBlend = nullptr;
    mVertexDecl = nullptr;
    mShaders = {};
    mWindowRT = nullptr;
}

//------------------------------------------------------------------------------

bool GPUQueryApp::pollEvents()
{
    bool running = SampleWindowApp::pollEvents();
    if (!running)
    {
        return false;
    }

    if (Input::getInstancePtr() != nullptr)
    {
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
            mAutoMoveD = true;
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_UP))
        {
            mHeavyLayers = std::min<uint32_t>(32u, mHeavyLayers + 2u);
        }
        if (T3D_INPUT.getKeyDown(APP_SCANCODE_DOWN))
        {
            mHeavyLayers = std::max<uint32_t>(2u, mHeavyLayers - 2u);
        }
        if (T3D_INPUT.getKey(APP_SCANCODE_LEFT))
        {
            mAutoMoveD = false;
            mTargetDX = std::max(12.0f, mTargetDX - 2.0f);
        }
        if (T3D_INPUT.getKey(APP_SCANCODE_RIGHT))
        {
            mAutoMoveD = false;
            mTargetDX = std::min(180.0f, mTargetDX + 2.0f);
        }
    }

    if (mMaxFrames > 0u && mRenderedFrames >= mMaxFrames)
    {
        return false;
    }
    return true;
}

//------------------------------------------------------------------------------

void GPUQueryApp::runNegativeContractTests(RHIContext *ctx)
{
    bool ok = true;

    // 1. nullptr 保护（帧外）
    if (!T3D_FAILED(ctx->beginQuery(nullptr))) { ok = false; }
    if (!T3D_FAILED(ctx->endQuery(nullptr)))   { ok = false; }
    QueryResult out {};
    out.samplesPassed = 0xCAFEBABECAFEBABEull;
    if (ctx->resolveQuery(nullptr, out) != QueryStatus::kInvalid
        || out.samplesPassed != 0xCAFEBABECAFEBABEull)
    {
        ok = false;
    }

    // 2. 帧外调用 beginQuery / endQuery 必须拒绝
    if (mSupportsOcclusion && mRing[0].occA != nullptr)
    {
        if (!T3D_FAILED(ctx->beginQuery(mRing[0].occA.get()))) { ok = false; }
        if (!T3D_FAILED(ctx->endQuery(mRing[0].occA.get())))   { ok = false; }
        // 未发起查询前（mIssuedSerial == 0）resolve 必为 kInvalid 且不破坏调用方缓冲
        QueryResult sentinel {};
        sentinel.samplesPassed = 0xA5A5A5A55A5A5A5Aull;
        QueryStatus st = ctx->resolveQuery(mRing[0].occA.get(), sentinel);
        if (st != QueryStatus::kInvalid || sentinel.samplesPassed != 0xA5A5A5A55A5A5A5Aull)
        {
            ok = false;
        }
    }
    if (mSupportsTimestamp && mRing[0].tsLightBegin != nullptr)
    {
        if (!T3D_FAILED(ctx->beginQuery(mRing[0].tsLightBegin.get()))) { ok = false; }
        if (!T3D_FAILED(ctx->endQuery(mRing[0].tsLightBegin.get())))   { ok = false; }
    }

    mStatus.negOk = ok;
    if (ok) { ++mStatus.totalPass; } else { ++mStatus.totalFail; }
    mNegDone = true;
}

//------------------------------------------------------------------------------

void GPUQueryApp::pollQueryRing(RHIContext *ctx, bool waitAll)
{
    const auto totalDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
    auto resolveWithOptWait = [&](RHIQuery *q, QueryResult &res) -> QueryStatus
    {
        QueryStatus st = ctx->resolveQuery(q, res);
        if (waitAll)
        {
            while (st == QueryStatus::kPending && std::chrono::steady_clock::now() < totalDeadline)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                st = ctx->resolveQuery(q, res);
            }
        }
        return st;
    };

    // 按 issuedFrame 从旧到新回收，保证历史波形与最新读回值严格按时间顺序推进
    uint32_t order[kRingSlots];
    uint32_t orderCount = 0u;
    for (uint32_t i = 0; i < kRingSlots; ++i)
    {
        if (mRing[i].inFlight && !mRing[i].resolved)
        {
            order[orderCount++] = i;
        }
    }
    std::sort(order, order + orderCount,
        [this](uint32_t a, uint32_t b)
        {
            return mRing[a].issuedFrame < mRing[b].issuedFrame;
        });

    for (uint32_t oi = 0; oi < orderCount; ++oi)
    {
        FrameQuerySlot &slot = mRing[order[oi]];

        // 先检测本槽最后一项是否就绪（非阻塞模式避免提前阻塞）
        RHIQuery *probeQ = mSupportsTimestamp ? slot.tsHeavyEnd.get()
            : (mSupportsBinary ? slot.binD.get()
                : (mSupportsOcclusion ? slot.occZero.get() : nullptr));
        if (probeQ == nullptr)
        {
            slot.inFlight = false;
            slot.resolved = true;
            continue;
        }

        QueryResult probeRes {};
        probeRes.samplesPassed = 0x1122334455667788ull;
        probeRes.timestamp = 0x8877665544332211ull;
        QueryStatus probeSt = resolveWithOptWait(probeQ, probeRes);
        if (probeSt == QueryStatus::kPending)
        {
            // 非阻塞哨兵校验：kPending 绝不能改写 outResult
            if (probeRes.samplesPassed != 0x1122334455667788ull
                || probeRes.timestamp != 0x8877665544332211ull)
            {
                mStatus.ringOk = false;
                ++mStatus.totalFail;
            }
            continue;
        }

        // 统一先采集该槽全部查询状态；多线程后端（如 D3D11/GL4）的 pollQueries 按哈希顺序发布结果，
        // 即使末尾 probeQ 已就绪，同槽其它查询也可能尚在发布中，非阻塞模式下留待下次轮询即可。
        QueryResult rOccA {}, rOccB {}, rOccC {}, rOccD {}, rOccZ {};
        QueryStatus sOccA = QueryStatus::kReady, sOccB = QueryStatus::kReady,
            sOccC = QueryStatus::kReady, sOccD = QueryStatus::kReady, sOccZ = QueryStatus::kReady;
        if (mSupportsOcclusion)
        {
            sOccA = resolveWithOptWait(slot.occA.get(), rOccA);
            sOccB = resolveWithOptWait(slot.occB.get(), rOccB);
            sOccC = resolveWithOptWait(slot.occC.get(), rOccC);
            sOccD = resolveWithOptWait(slot.occD.get(), rOccD);
            sOccZ = resolveWithOptWait(slot.occZero.get(), rOccZ);
            if (!waitAll && (sOccA == QueryStatus::kPending || sOccB == QueryStatus::kPending
                || sOccC == QueryStatus::kPending || sOccD == QueryStatus::kPending
                || sOccZ == QueryStatus::kPending))
            {
                continue;
            }
        }

        QueryResult rBinA {}, rBinB {}, rBinC {}, rBinD {};
        QueryStatus sBinA = QueryStatus::kReady, sBinB = QueryStatus::kReady,
            sBinC = QueryStatus::kReady, sBinD = QueryStatus::kReady;
        if (mSupportsBinary)
        {
            sBinA = resolveWithOptWait(slot.binA.get(), rBinA);
            sBinB = resolveWithOptWait(slot.binB.get(), rBinB);
            sBinC = resolveWithOptWait(slot.binC.get(), rBinC);
            sBinD = resolveWithOptWait(slot.binD.get(), rBinD);
            if (!waitAll && (sBinA == QueryStatus::kPending || sBinB == QueryStatus::kPending
                || sBinC == QueryStatus::kPending || sBinD == QueryStatus::kPending))
            {
                continue;
            }
        }

        QueryResult rLB {}, rLE {}, rHB {}, rHE {};
        QueryStatus sLB = QueryStatus::kReady, sLE = QueryStatus::kReady,
            sHB = QueryStatus::kReady, sHE = QueryStatus::kReady;
        if (mSupportsTimestamp)
        {
            sLB = resolveWithOptWait(slot.tsLightBegin.get(), rLB);
            sLE = resolveWithOptWait(slot.tsLightEnd.get(), rLE);
            sHB = resolveWithOptWait(slot.tsHeavyBegin.get(), rHB);
            sHE = resolveWithOptWait(slot.tsHeavyEnd.get(), rHE);
            if (!waitAll && (sLB == QueryStatus::kPending || sLE == QueryStatus::kPending
                || sHB == QueryStatus::kPending || sHE == QueryStatus::kPending))
            {
                continue;
            }
        }

        // 该槽全部 GPU 查询已完成，统一读取并做严格自检
        if (mSupportsOcclusion)
        {
            const uint64_t vA = rOccA.samplesPassed;
            const uint64_t vB = rOccB.samplesPassed;
            const uint64_t vC = rOccC.samplesPassed;
            const uint64_t vD = rOccD.samplesPassed;
            const uint64_t vZ = rOccZ.samplesPassed;

            const bool allReady = (sOccA == QueryStatus::kReady && sOccB == QueryStatus::kReady
                && sOccC == QueryStatus::kReady && sOccD == QueryStatus::kReady && sOccZ == QueryStatus::kReady);
            // 允许极少量跨后端光栅化边界舍入容差（±64px）；Metal/D3D11 单采样下精确命中 4096 / 0 / 2048 / 0
            const bool areasOk = allReady
                && withinTolerance(vA, 4096u, 64u)
                && (vB == 0u)
                && withinTolerance(vC, 2048u, 64u)
                && (vZ == 0u)
                && (vA > vC) && (vC > vB);

            mLatestOccA = vA;
            mLatestOccB = vB;
            mLatestOccC = vC;
            mLatestOccD = vD;
            mLatestOccZero = vZ;
            ++mStatus.occResolvedCount;

            mStatus.dynMinSamples = std::min(mStatus.dynMinSamples, vD);
            mStatus.dynMaxSamples = std::max(mStatus.dynMaxSamples, vD);

            // 验证目标 D 像素数与遮挡墙 x=136 的几何覆盖关系一致
            const float wallX = 136.0f;
            const float dLeft = slot.targetDX;
            const float dRight = slot.targetDX + 48.0f;
            const float visW = std::max(0.0f, std::min(dRight, wallX) - dLeft);
            const uint64_t expectedD = static_cast<uint64_t>(std::round(visW * 48.0f));
            const bool dynThisFrameOk = allReady && withinTolerance(vD, expectedD, 96u);

            if (!areasOk)
            {
                mStatus.occOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "GPUQueryApp: Occlusion check FAILED (F#%llu): A=%llu B=%llu C=%llu D=%llu Zero=%llu",
                    static_cast<unsigned long long>(slot.issuedFrame),
                    static_cast<unsigned long long>(vA), static_cast<unsigned long long>(vB),
                    static_cast<unsigned long long>(vC), static_cast<unsigned long long>(vD),
                    static_cast<unsigned long long>(vZ));
            }
            else
            {
                ++mStatus.totalPass;
            }

            if (!dynThisFrameOk)
            {
                mStatus.dynOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "GPUQueryApp: Dynamic Target D check FAILED (F#%llu, x=%.1f): actual=%llu expected=%llu",
                    static_cast<unsigned long long>(slot.issuedFrame),
                    slot.targetDX,
                    static_cast<unsigned long long>(vD),
                    static_cast<unsigned long long>(expectedD));
            }
            else
            {
                ++mStatus.totalPass;
            }
        }

        if (mSupportsBinary)
        {
            const uint64_t bA = rBinA.samplesPassed;
            const uint64_t bB = rBinB.samplesPassed;
            const uint64_t bC = rBinC.samplesPassed;
            const uint64_t bD = rBinD.samplesPassed;

            const bool allReady = (sBinA == QueryStatus::kReady && sBinB == QueryStatus::kReady
                && sBinC == QueryStatus::kReady && sBinD == QueryStatus::kReady);
            const bool binDomainOk = allReady
                && (bA == 1u) && (bB == 0u) && (bC == 1u)
                && (bD == 0u || bD == 1u);
            const bool binConsistent = !mSupportsOcclusion || ((bD != 0u) == (mLatestOccD > 0u));

            mLatestBinA = bA;
            mLatestBinB = bB;
            mLatestBinC = bC;
            mLatestBinD = bD;
            ++mStatus.binResolvedCount;

            if (!binDomainOk || !binConsistent)
            {
                mStatus.binOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "GPUQueryApp: BinaryOcclusion check FAILED (F#%llu): A=%llu B=%llu C=%llu D=%llu (occD=%llu)",
                    static_cast<unsigned long long>(slot.issuedFrame),
                    static_cast<unsigned long long>(bA), static_cast<unsigned long long>(bB),
                    static_cast<unsigned long long>(bC), static_cast<unsigned long long>(bD),
                    static_cast<unsigned long long>(mLatestOccD));
            }
            else
            {
                ++mStatus.totalPass;
            }
        }

        if (mSupportsTimestamp)
        {
            const uint64_t tLB = rLB.timestamp;
            const uint64_t tLE = rLE.timestamp;
            const uint64_t tHB = rHB.timestamp;
            const uint64_t tHE = rHE.timestamp;

            const bool allReady = (sLB == QueryStatus::kReady && sLE == QueryStatus::kReady
                && sHB == QueryStatus::kReady && sHE == QueryStatus::kReady);
            const bool ordered = allReady && (tLE >= tLB) && (tHE >= tHB) && (tHE > tHB);

            if (ordered)
            {
                mLatestTsLightBegin = tLB;
                mLatestTsLightEnd   = tLE;
                mLatestTsHeavyBegin = tHB;
                mLatestTsHeavyEnd   = tHE;
                mLatestLightMs = static_cast<double>(tLE - tLB) / 1000000.0;
                mLatestHeavyMs = static_cast<double>(tHE - tHB) / 1000000.0;
                ++mStatus.tsResolvedCount;
                if (mLatestHeavyMs > mLatestLightMs)
                {
                    ++mStatus.tsHeavyGreaterCnt;
                }
                ++mStatus.totalPass;
            }
            else if (sLB == QueryStatus::kDisjoint || sLE == QueryStatus::kDisjoint
                || sHB == QueryStatus::kDisjoint || sHE == QueryStatus::kDisjoint)
            {
                // 系统频率切换导致偶发 disjoint 属合法状态，不记为致命错误
                T3D_LOG_WARNING(LOG_TAG_APP,
                    "GPUQueryApp: Timestamp disjoint observed on F#%llu (non-fatal)",
                    static_cast<unsigned long long>(slot.issuedFrame));
            }
            else
            {
                mStatus.tsOk = false;
                ++mStatus.totalFail;
                T3D_LOG_ERROR(LOG_TAG_APP,
                    "GPUQueryApp: Timestamp check FAILED (F#%llu): st=(%d,%d,%d,%d) light=[%llu..%llu] heavy=[%llu..%llu]",
                    static_cast<unsigned long long>(slot.issuedFrame),
                    static_cast<int>(sLB), static_cast<int>(sLE),
                    static_cast<int>(sHB), static_cast<int>(sHE),
                    static_cast<unsigned long long>(tLB), static_cast<unsigned long long>(tLE),
                    static_cast<unsigned long long>(tHB), static_cast<unsigned long long>(tHE));
            }
        }

        // 记录滚动波形历史
        mHistOccD[mHistHead]    = static_cast<float>(mLatestOccD);
        mHistLightMs[mHistHead] = static_cast<float>(mLatestLightMs);
        mHistHeavyMs[mHistHead] = static_cast<float>(mLatestHeavyMs);
        mHistHead = (mHistHead + 1u) % kHistoryLen;
        if (mHistCount < kHistoryLen)
        {
            ++mHistCount;
        }

        slot.resolved = true;
        slot.inFlight = false;
    }
}

//------------------------------------------------------------------------------

void GPUQueryApp::onPreRender()
{
    if (!mReady)
    {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - mLastFrameTime).count();
    mLastFrameTime = now;
    dt = std::min(dt, 0.05f);

    if (!mPaused)
    {
        // 在 --frames 自动化模式下使用固定步长，确保 120 帧内完整覆盖可见->半遮挡->全遮挡全周期
        const float step = (mMaxFrames > 0u) ? (1.0f / 30.0f) : dt;
        mAnimTime += step;
        if (mAutoMoveD)
        {
            // 在 x=[20..176] 之间正弦往返：左端 100% 可见，右端 100% 藏入墙后（墙 x=136..232）
            const float phase = 0.5f - 0.5f * std::cos(mAnimTime * 1.45f);
            mTargetDX = 20.0f + phase * 156.0f;
        }
    }

    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx != nullptr)
    {
        if (!mNegDone)
        {
            runNegativeContractTests(ctx.get());
        }
        // 帧前非阻塞回收已完成的查询槽
        pollQueryRing(ctx.get(), false);
    }
}

//------------------------------------------------------------------------------

void GPUQueryApp::renderOffscreenScene(RHIContext *ctx, FrameQuerySlot *slot)
{
    ctx->setRenderTarget(mSceneTarget.get());
    const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    ctx->setViewport(fullVP);
    ctx->clearColor(ColorRGBA(0.08f, 0.11f, 0.17f, 1.0f));
    ctx->clearDepthStencil(1.0f, 0);

    ctx->setVertexShader(mShaders.solidVS.get());
    ctx->setPixelShader(mShaders.solidPS.get());
    ctx->setVertexDeclaration(mVertexDecl.get());
    ctx->setBlendState(mBlend.get());
    ctx->setRasterizerState(mRaster.get());
    ctx->setPrimitiveType(PrimitiveType::kTriangleList);

    // 1. 先绘制前景不透明遮挡墙（写深度 z=0.25）
    writeCB(ctx, mCBs[0].get(), 1.0f, 1.0f, 1.0f, 1.0f);
    ctx->setVSConstantBuffers(0, { mCBs[0].get() });
    ctx->setDepthStencilState(mDepthWrite.get());
    bindVB(ctx, mVbWall.get());
    ctx->render(6, 0);

    // 2. 用只读深度测试依次绘制并查询 A / B / C / D（含 Counting 与 Binary）
    ctx->setDepthStencilState(mDepthTestOnly.get());

    const float ndcOffsetD = (mTargetDX / static_cast<float>(kSceneW)) * 2.0f;
    writeCB(ctx, mCBs[1].get(), 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, ndcOffsetD, 0.0f);

    if (slot == nullptr || (!mSupportsOcclusion && !mSupportsBinary))
    {
        // 所有查询槽仍在在途（或后端不支持遮挡查询）时，照常绘制场景几何以保持画面流畅，不阻塞主线程
        ctx->setVSConstantBuffers(0, { mCBs[0].get() });
        bindVB(ctx, mVbTargetA.get());
        ctx->render(6, 0);
        bindVB(ctx, mVbTargetB.get());
        ctx->render(6, 0);
        bindVB(ctx, mVbTargetC.get());
        ctx->render(6, 0);
        ctx->setVSConstantBuffers(0, { mCBs[1].get() });
        bindVB(ctx, mVbTargetD.get());
        ctx->render(6, 0);
    }

    if (slot != nullptr && mSupportsOcclusion)
    {
        // 记录复用前 serial，验证每次 beginQuery/endQuery 单调递增
        const uint32_t prevSerialA = slot->occA->getIssuedSerial();

        // Target A
        ctx->setVSConstantBuffers(0, { mCBs[0].get() });
        ctx->beginQuery(slot->occA.get());
        bindVB(ctx, mVbTargetA.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->occA.get());

        if (slot->occA->getIssuedSerial() <= prevSerialA)
        {
            mStatus.ringOk = false;
            ++mStatus.totalFail;
        }
        slot->serialOccA = slot->occA->getIssuedSerial();

        // 在第 1 帧顺便执行帧内负例契约校验（嵌套遮挡 / 不匹配 endQuery / 对 Timestamp 调 beginQuery）
        if (mRenderedFrames == 0u)
        {
            bool inFrameNegOk = true;
            if (ctx->beginQuery(slot->occB.get()) == T3D_OK)
            {
                if (!T3D_FAILED(ctx->beginQuery(slot->occC.get()))) { inFrameNegOk = false; }
                if (!T3D_FAILED(ctx->endQuery(slot->occC.get())))   { inFrameNegOk = false; }
                if (mSupportsTimestamp && slot->tsLightBegin != nullptr
                    && !T3D_FAILED(ctx->beginQuery(slot->tsLightBegin.get())))
                {
                    inFrameNegOk = false;
                }
                bindVB(ctx, mVbTargetB.get());
                ctx->render(6, 0);
                if (ctx->endQuery(slot->occB.get()) != T3D_OK) { inFrameNegOk = false; }
            }
            else
            {
                inFrameNegOk = false;
            }
            if (!inFrameNegOk)
            {
                mStatus.negOk = false;
                ++mStatus.totalFail;
            }
            else
            {
                ++mStatus.totalPass;
            }
        }
        else
        {
            // Target B（全遮挡）
            ctx->beginQuery(slot->occB.get());
            bindVB(ctx, mVbTargetB.get());
            ctx->render(6, 0);
            ctx->endQuery(slot->occB.get());
        }

        // Target C（半遮挡）
        ctx->beginQuery(slot->occC.get());
        bindVB(ctx, mVbTargetC.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->occC.get());

        // Target D（动态巡游）
        ctx->setVSConstantBuffers(0, { mCBs[1].get() });
        ctx->beginQuery(slot->occD.get());
        bindVB(ctx, mVbTargetD.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->occD.get());

        // 零绘制对照查询
        ctx->beginQuery(slot->occZero.get());
        ctx->endQuery(slot->occZero.get());
    }

    if (slot != nullptr && mSupportsBinary)
    {
        // BinaryOcclusion 独立采样 4 个目标（与 Counting 分开，避免嵌套）
        ctx->setVSConstantBuffers(0, { mCBs[0].get() });
        ctx->beginQuery(slot->binA.get());
        bindVB(ctx, mVbTargetA.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->binA.get());

        ctx->beginQuery(slot->binB.get());
        bindVB(ctx, mVbTargetB.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->binB.get());

        ctx->beginQuery(slot->binC.get());
        bindVB(ctx, mVbTargetC.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->binC.get());

        ctx->setVSConstantBuffers(0, { mCBs[1].get() });
        ctx->beginQuery(slot->binD.get());
        bindVB(ctx, mVbTargetD.get());
        ctx->render(6, 0);
        ctx->endQuery(slot->binD.get());
        slot->serialBinD = slot->binD->getIssuedSerial();
    }

    // 3. 查询结束后，关闭深度测试叠加前景提示框：
    //    - B 的淡红虚框（标识“藏在墙后但 GPU 报 0 像素”）
    //    - D 的实时状态边框（GPU BinD==1 亮绿 / BinD==0 亮红！）
    ctx->setDepthStencilState(mDepthOff.get());
    ctx->setVSConstantBuffers(0, { mCBs[0].get() });
    bindVB(ctx, mVbTargetBOutline.get());
    ctx->render(24, 0);

    const bool dVis = (mLatestBinD != 0u) || (!mSupportsBinary && mLatestOccD > 0u);
    writeCB(ctx, mCBs[2].get(),
        dVis ? 0.25f : 0.96f,
        dVis ? 0.98f : 0.26f,
        dVis ? 0.45f : 0.26f,
        1.0f, 0.0f, 0.0f, ndcOffsetD, 0.0f);
    ctx->setVSConstantBuffers(0, { mCBs[2].get() });
    bindVB(ctx, mVbTargetDOutline.get());
    ctx->render(24, 0);

    // 若配置了 --dump-ppm 且支持读回，顺手提交一次离屏场景快照
    if (!mDumpPpmPath.empty() && mSupportsReadback)
    {
        ReadbackRegion reg {};
        mSceneSnapHandle = ctx->map(mSceneColorRT->getPixelBuffer(), reg);
    }
}

//------------------------------------------------------------------------------

void GPUQueryApp::renderTimestampWorkload(RHIContext *ctx, FrameQuerySlot &slot)
{
    if (!mSupportsTimestamp)
    {
        return;
    }

    ctx->setRenderTarget(mWorkTarget.get());
    const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    ctx->setViewport(fullVP);
    ctx->clearColor(ColorRGBA(0.05f, 0.07f, 0.11f, 1.0f));

    ctx->setVertexShader(mShaders.solidVS.get());
    ctx->setPixelShader(mShaders.workloadPS.get());
    ctx->setVertexDeclaration(mVertexDecl.get());
    ctx->setBlendState(mBlend.get());
    ctx->setRasterizerState(mRaster.get());
    ctx->setDepthStencilState(mDepthOff.get());
    ctx->setPrimitiveType(PrimitiveType::kTriangleList);
    bindVB(ctx, mVbWorkQuad.get());

    // 1. Light Pass (1 draw, 2 iters)
    writeCB(ctx, mCBs[3].get(), 0.30f, 0.72f, 0.96f, 1.0f, 2.0f, mAnimTime);
    ctx->setVSConstantBuffers(0, { mCBs[3].get() });
    ctx->setPSConstantBuffers(0, { mCBs[3].get() });
    ctx->endQuery(slot.tsLightBegin.get());
    ctx->render(6, 0);
    ctx->endQuery(slot.tsLightEnd.get());

    // 2. Heavy Pass (mHeavyLayers draws, 220 iters, 启用加法混合确保全层真实片元执行)
    ctx->setBlendState(mBlendAdd.get());
    writeCB(ctx, mCBs[4].get(), 0.08f, 0.05f, 0.02f, 1.0f, 220.0f, mAnimTime);
    ctx->setVSConstantBuffers(0, { mCBs[4].get() });
    ctx->setPSConstantBuffers(0, { mCBs[4].get() });
    ctx->endQuery(slot.tsHeavyBegin.get());
    for (uint32_t i = 0; i < mHeavyLayers; ++i)
    {
        ctx->render(6, 0);
    }
    ctx->endQuery(slot.tsHeavyEnd.get());
    ctx->setBlendState(mBlend.get());
    slot.serialTsHeavy = slot.tsHeavyEnd->getIssuedSerial();
}

//------------------------------------------------------------------------------

void GPUQueryApp::renderDashboard(RHIContext *ctx)
{
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rName = (renderer != nullptr) ? renderer->getName().c_str() : "RHI";

    DashboardSnapshot snap {};
    snap.rendererName = rName;
    snap.supportsOcc  = mSupportsOcclusion;
    snap.supportsBin  = mSupportsBinary;
    snap.supportsTs   = mSupportsTimestamp;
    snap.allOk        = mStatus.allOk();
    snap.occOk        = mStatus.occOk;
    snap.binOk        = mStatus.binOk;
    snap.dynOk        = mStatus.dynOk;
    snap.ringOk       = mStatus.ringOk;
    snap.tsOk         = mStatus.tsOk;
    snap.negOk        = mStatus.negOk;
    snap.frameIdx     = mRenderedFrames;
    snap.heavyLayers  = mHeavyLayers;
    snap.targetDX     = mTargetDX;
    snap.occA         = mLatestOccA;
    snap.occB         = mLatestOccB;
    snap.occC         = mLatestOccC;
    snap.occD         = mLatestOccD;
    snap.occZero      = mLatestOccZero;
    snap.binA         = mLatestBinA;
    snap.binB         = mLatestBinB;
    snap.binC         = mLatestBinC;
    snap.binD         = mLatestBinD;
    snap.lightMs      = mLatestLightMs;
    snap.heavyMs      = mLatestHeavyMs;
    snap.histOccD     = mHistOccD.data();
    snap.histLightMs  = mHistLightMs.data();
    snap.histHeavyMs  = mHistHeavyMs.data();
    snap.histHead     = mHistHead;
    snap.histCount    = mHistCount;
    snap.histLen      = kHistoryLen;

    std::vector<PosUVColorVertex> hudVerts;
    hudVerts.reserve(24576);
    HudDrawer drawer;
    drawer.canvasW  = kCanvasW;
    drawer.canvasH  = kCanvasH;
    drawer.gpuVerts = &hudVerts;
    drawDashboardPanels(drawer, snap, false);

    const uint32_t drawVerts = static_cast<uint32_t>(
        std::min<size_t>(hudVerts.size(), mHudDynamicMaxVerts));

    ctx->setRenderTarget(mWindowRT.get());
    const Viewport fullVP { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
    ctx->setViewport(fullVP);
    ctx->clearColor(ColorRGBA(0.06f, 0.07f, 0.11f, 1.0f));

    ctx->setVertexShader(mShaders.solidVS.get());
    ctx->setPixelShader(mShaders.solidPS.get());
    ctx->setVertexDeclaration(mVertexDecl.get());
    ctx->setBlendState(mBlend.get());
    ctx->setRasterizerState(mRaster.get());
    ctx->setDepthStencilState(mDepthOff.get());
    ctx->setPrimitiveType(PrimitiveType::kTriangleList);

    writeCB(ctx, mCBs[5].get(), 1.0f, 1.0f, 1.0f, 1.0f);
    ctx->setVSConstantBuffers(0, { mCBs[5].get() });

    if (drawVerts > 0u)
    {
        Buffer slice;
        slice.DataSize = static_cast<size_t>(drawVerts) * sizeof(PosUVColorVertex);
        slice.Data = reinterpret_cast<uint8_t *>(hudVerts.data());
        ctx->writeBuffer(mVbHudDynamic.get(), slice, true, 0);
        bindVB(ctx, mVbHudDynamic.get());
        ctx->render(drawVerts, 0);
    }

    // 贴出左侧实时 256x256 单采样深度遮挡测试场景纹理
    ctx->setPixelShader(mShaders.sample2DPS.get());
    PixelBuffers pbs { mSceneColorRT->getPixelBuffer() };
    TextureSubresources subs { makeSub0() };
    ctx->setPSPixelBuffers(0, pbs, subs);
    Samplers samps { mPointSampler.get() };
    ctx->setPSSamplers(0, samps);
    bindVB(ctx, mVbSceneBlit.get());
    ctx->render(6, 0);
    PixelBuffers nullPbs { nullptr };
    ctx->setPSPixelBuffers(0, nullPbs, subs);
}

//------------------------------------------------------------------------------

void GPUQueryApp::onRender()
{
    if (!mReady)
    {
        return;
    }

    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx == nullptr)
    {
        return;
    }

    // 严格非阻塞：D3D11 / GL4 / GLES3 在 endRender() 中于 RHI 线程轮询发布查询结果，
    // 绝不能在主线程 onRender() 里自旋等待，否则在 RHI 线程空闲时会死等整个超时窗口导致 FPS 暴跌。
    pollQueryRing(ctx.get(), false);

    FrameQuerySlot *freeSlot = nullptr;
    for (uint32_t i = 0; i < kRingSlots; ++i)
    {
        const uint32_t idx = (mNextSlotIdx + i) % kRingSlots;
        if (!mRing[idx].inFlight || mRing[idx].resolved)
        {
            freeSlot = &mRing[idx];
            mNextSlotIdx = (idx + 1u) % kRingSlots;
            break;
        }
    }

    if (freeSlot != nullptr)
    {
        freeSlot->inFlight    = true;
        freeSlot->resolved    = false;
        freeSlot->issuedFrame = mRenderedFrames;
        freeSlot->targetDX    = mTargetDX;
        freeSlot->heavyLayers = mHeavyLayers;
    }

    renderOffscreenScene(ctx.get(), freeSlot);
    if (freeSlot != nullptr)
    {
        renderTimestampWorkload(ctx.get(), *freeSlot);
    }
    renderDashboard(ctx.get());

    ++mRenderedFrames;
}

//------------------------------------------------------------------------------

void GPUQueryApp::onPostRender()
{
    if (!mReady)
    {
        return;
    }

    RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
    if (ctx != nullptr)
    {
        // 非阻塞回收已完成的历史槽
        pollQueryRing(ctx.get(), false);

        // 消费可选的离屏场景快照（仅在开启 --dump-ppm 时生效）
        if (mSceneSnapHandle.isValid())
        {
            Buffer snapBuf;
            const size_t expectedBytes = static_cast<size_t>(kSceneW) * kSceneH * 4u;
            if (ctx->unmap(mSceneSnapHandle, snapBuf) == T3D_OK
                && snapBuf.Data != nullptr && snapBuf.DataSize == expectedBytes)
            {
                mLatestSceneCpu.assign(snapBuf.Data, snapBuf.Data + snapBuf.DataSize);
            }
            snapBuf.release();
            mSceneSnapHandle = ReadbackHandle {};
        }
    }

    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<float>(now - mLastTitleUpdateTime).count() >= 0.15f)
    {
        mLastTitleUpdateTime = now;
        updateWindowTitle();
    }
}

//------------------------------------------------------------------------------

void GPUQueryApp::updateWindowTitle()
{
    RenderWindowPtr rw = T3D_AGENT.getDefaultRenderWindow();
    if (rw == nullptr)
    {
        return;
    }
    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rName = (renderer != nullptr) ? renderer->getName().c_str() : "RHI";

    char titleBuf[512] = { 0 };
    snprintf(titleBuf, sizeof(titleBuf) - 1,
        "%s [%s] | %s | F#%u | Occ(A=%llu B=%llu C=%llu D=%llu) BinD=%llu | TS Light=%.3fms Heavy(%ux)=%.3fms | [Space/Arrows/A/UpDown/ESC]",
        TINY3D_SAMPLE_NAME,
        rName,
        mStatus.allOk() ? "ALL PASS" : "FAIL",
        mRenderedFrames,
        static_cast<unsigned long long>(mLatestOccA),
        static_cast<unsigned long long>(mLatestOccB),
        static_cast<unsigned long long>(mLatestOccC),
        static_cast<unsigned long long>(mLatestOccD),
        static_cast<unsigned long long>(mLatestBinD),
        mLatestLightMs,
        mHeavyLayers,
        mLatestHeavyMs);
    mBaseWindowTitle = titleBuf;
    mTitleInitialized = true;
    const FPSStats &stats = T3D_AGENT.getFPSStats();
    if (stats.sampleCount > 0)
    {
        char fullTitle[576] = { 0 };
        snprintf(fullTitle, sizeof(fullTitle) - 1,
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

bool GPUQueryApp::dumpDashboardPPM(const String &path) const
{
    if (path.empty())
    {
        return false;
    }

    RHIRendererPtr renderer = T3D_AGENT.getActiveRHIRenderer();
    const char *rName = (renderer != nullptr) ? renderer->getName().c_str() : "RHI";

    DashboardSnapshot snap {};
    snap.rendererName = rName;
    snap.supportsOcc  = mSupportsOcclusion;
    snap.supportsBin  = mSupportsBinary;
    snap.supportsTs   = mSupportsTimestamp;
    snap.allOk        = mStatus.allOk();
    snap.occOk        = mStatus.occOk;
    snap.binOk        = mStatus.binOk;
    snap.dynOk        = mStatus.dynOk;
    snap.ringOk       = mStatus.ringOk;
    snap.tsOk         = mStatus.tsOk;
    snap.negOk        = mStatus.negOk;
    snap.frameIdx     = mRenderedFrames;
    snap.heavyLayers  = mHeavyLayers;
    snap.targetDX     = mTargetDX;
    snap.occA         = mLatestOccA;
    snap.occB         = mLatestOccB;
    snap.occC         = mLatestOccC;
    snap.occD         = mLatestOccD;
    snap.occZero      = mLatestOccZero;
    snap.binA         = mLatestBinA;
    snap.binB         = mLatestBinB;
    snap.binC         = mLatestBinC;
    snap.binD         = mLatestBinD;
    snap.lightMs      = mLatestLightMs;
    snap.heavyMs      = mLatestHeavyMs;
    snap.histOccD     = mHistOccD.data();
    snap.histLightMs  = mHistLightMs.data();
    snap.histHeavyMs  = mHistHeavyMs.data();
    snap.histHead     = mHistHead;
    snap.histCount    = mHistCount;
    snap.histLen      = kHistoryLen;

    std::vector<uint8_t> canvas(static_cast<size_t>(kCanvasW) * kCanvasH * 3u, 15u);
    HudDrawer drawer;
    drawer.canvasW = kCanvasW;
    drawer.canvasH = kCanvasH;
    drawer.cpuRgb  = &canvas;
    drawDashboardPanels(drawer, snap, true);

    if (!mLatestSceneCpu.empty())
    {
        blitNearestRGBA(canvas, kCanvasW, kCanvasH,
            mLatestSceneCpu, kSceneW, kSceneH, 28u, 90u, 420u, 420u);
    }

    FILE *fp = std::fopen(path.c_str(), "wb");
    if (fp == nullptr)
    {
        return false;
    }
    std::fprintf(fp, "P6\n%u %u\n255\n", kCanvasW, kCanvasH);
    const size_t written = std::fwrite(canvas.data(), 1u, canvas.size(), fp);
    std::fclose(fp);
    return written == canvas.size();
}

//------------------------------------------------------------------------------

void GPUQueryApp::applicationWillTerminate()
{
    if (mReady)
    {
        // 退出前先同步 RHI 线程让末帧 endRender() 中的 pollQueries() 执行完毕，再非阻塞收齐结果；
        // 仅在尚未收到任何样本时（如极短 --frames 运行在异步回调后端）才做短暂有界等待。
        T3D_AGENT.syncRHIThread();
        RHIContextPtr ctx = T3D_AGENT.getActiveRHIContext();
        if (ctx != nullptr)
        {
            pollQueryRing(ctx.get(), false);
            const bool needMore = (mSupportsOcclusion && mStatus.occResolvedCount == 0u)
                || (mSupportsBinary && mStatus.binResolvedCount == 0u)
                || (mSupportsTimestamp && mStatus.tsResolvedCount == 0u);
            if (needMore)
            {
                pollQueryRing(ctx.get(), true);
            }
        }

        if (!mDumpPpmPath.empty())
        {
            if (dumpDashboardPPM(mDumpPpmPath))
            {
                T3D_LOG_INFO(LOG_TAG_APP, "GPUQueryApp: exported dashboard verification image -> %s",
                    mDumpPpmPath.c_str());
            }
            else
            {
                T3D_LOG_WARNING(LOG_TAG_APP, "GPUQueryApp: failed to export dashboard PPM -> %s",
                    mDumpPpmPath.c_str());
            }
        }

        const bool hasEnoughSamples = (!mSupportsOcclusion || mStatus.occResolvedCount > 0u)
            && (!mSupportsBinary || mStatus.binResolvedCount > 0u)
            && (!mSupportsTimestamp || mStatus.tsResolvedCount > 0u);
        const bool dynRangeOk = !mSupportsOcclusion || mPaused || !mAutoMoveD || (mRenderedFrames < 60u)
            || (mStatus.dynMaxSamples >= 1800u && mStatus.dynMinSamples <= 400u);
        if (!dynRangeOk)
        {
            mStatus.dynOk = false;
            ++mStatus.totalFail;
        }
        const bool tsSeparationOk = !mSupportsTimestamp || (mStatus.tsResolvedCount == 0u)
            || (mStatus.tsHeavyGreaterCnt > 0u);
        if (!tsSeparationOk)
        {
            mStatus.tsOk = false;
            ++mStatus.totalFail;
        }

        const bool allOk = hasEnoughSamples && mStatus.allOk() && (mStatus.totalFail == 0u);
        T3D_LOG_INFO(LOG_TAG_APP,
            "GPUQueryApp : SUMMARY -> %s (frames=%u, pass=%llu, fail=%llu | OCC=%d BIN=%d DYN=%d[%llu..%llu] RNG=%d TS=%d[light=%.3fms heavy=%.3fms heavy>light:%llu/%llu] NEG=%d)",
            allOk ? "ALL PASS" : "FAILED",
            mRenderedFrames,
            static_cast<unsigned long long>(mStatus.totalPass),
            static_cast<unsigned long long>(mStatus.totalFail),
            mStatus.occOk ? 1 : 0,
            mStatus.binOk ? 1 : 0,
            mStatus.dynOk ? 1 : 0,
            static_cast<unsigned long long>(mStatus.dynMinSamples == UINT64_MAX ? 0u : mStatus.dynMinSamples),
            static_cast<unsigned long long>(mStatus.dynMaxSamples),
            mStatus.ringOk ? 1 : 0,
            mStatus.tsOk ? 1 : 0,
            mLatestLightMs,
            mLatestHeavyMs,
            static_cast<unsigned long long>(mStatus.tsHeavyGreaterCnt),
            static_cast<unsigned long long>(mStatus.tsResolvedCount),
            mStatus.negOk ? 1 : 0);
        mExitCode = allOk ? T3D_OK : T3D_ERR_FAIL;
    }

    mReady = false;
    releaseResources();
}
