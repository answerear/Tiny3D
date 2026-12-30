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

#include "TextureUpdateBehaviour.h"
#include "Kernel/T3DTime.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    void encodeBC3SolidBlock(uint8_t dst[16], uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        // Alpha block: alpha0 = alpha1 = a, indices = 0
        dst[0] = a;
        dst[1] = a;
        std::memset(dst + 2, 0, 6);

        // Color block: RGB565 c0 = c1, indices = 0
        const uint16_t r5 = static_cast<uint16_t>((static_cast<uint32_t>(r) * 31u + 127u) / 255u);
        const uint16_t g6 = static_cast<uint16_t>((static_cast<uint32_t>(g) * 63u + 127u) / 255u);
        const uint16_t b5 = static_cast<uint16_t>((static_cast<uint32_t>(b) * 31u + 127u) / 255u);
        const uint16_t c565 = static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);

        dst[8]  = static_cast<uint8_t>(c565 & 0xFFu);
        dst[9]  = static_cast<uint8_t>((c565 >> 8) & 0xFFu);
        dst[10] = dst[8];
        dst[11] = dst[9];
        std::memset(dst + 12, 0, 4);
    }

    namespace
    {
        Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t)
        {
            const Real t2 = t * t;
            const Real t3 = t2 * t;
            return (p1 * 2.0f
                + (p2 - p0) * t
                + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
                + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
        }

        void writeRGBA(uint8_t *p, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
        {
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = a;
        }
    }

    //--------------------------------------------------------------------------

    TextureUpdateBehaviour::TextureUpdateBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::addWaypoint(const Vector3 &eye, const Vector3 &target)
    {
        mWaypoints.push_back({eye, target});
    }

    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::initExpectedSnapshots(
        const std::vector<uint8_t> &b2Mip0, const std::vector<uint8_t> &b2Mip1,
        const std::vector<uint8_t> &b3Mip0, const std::vector<uint8_t> &b3Mip1,
        const std::vector<uint8_t> &b4Slice0, const std::vector<uint8_t> &b4Slice1, const std::vector<uint8_t> &b4Slice2Mip1,
        const std::vector<uint8_t> &b5Volume,
        const std::vector<uint8_t> &b6Face4Mip0, const std::vector<uint8_t> &b6Face2Mip1)
    {
        mBooth2BaseMip0 = b2Mip0;
        mBooth2BaseMip1 = b2Mip1;
        mExpectedBooth2Mip0 = b2Mip0;
        mExpectedBooth2Mip1 = b2Mip1;

        mExpectedBooth3Mip0 = b3Mip0;
        mExpectedBooth3Mip1 = b3Mip1;

        mExpectedBooth4Slice0 = b4Slice0;
        mExpectedBooth4Slice1 = b4Slice1;
        mExpectedBooth4Slice2Mip1 = b4Slice2Mip1;

        mExpectedBooth5 = b5Volume;

        mBooth6BaseFace4 = b6Face4Mip0;
        mExpectedBooth6Face4Mip0 = b6Face4Mip0;
        mExpectedBooth6Face2Mip1 = b6Face2Mip1;
    }

    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::onAwake()
    {
        if (mCamera == nullptr && getGameObject() != nullptr)
        {
            mCamera = getGameObject()->getComponent<Camera>();
        }
        updateCamera(0.0f);
    }

    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::onUpdate()
    {
        // Time::deltaTime() 单位为毫秒
        const Real dt = std::min<Real>(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
        mElapsed += dt;

        updateCamera(dt);
        updateBooth1(mElapsed);
        updateBooth2(mElapsed);
        updateBooth3(mElapsed);
        updateBooth4(mElapsed);
        updateBooth5(mElapsed);
        updateBooth6(mElapsed);

        ++mUpdateSteps;
    }

    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateCamera(Real /*dt*/)
    {
        const size_t count = mWaypoints.size();
        if (mCamera == nullptr || count < 2 || mSegmentSeconds <= REAL_ZERO)
        {
            return;
        }

        const Real loopSeconds = mSegmentSeconds * static_cast<Real>(count);
        const Real localT = std::fmod(mElapsed, loopSeconds);
        const Real segment = localT / mSegmentSeconds;
        const size_t i1 = static_cast<size_t>(segment) % count;
        const Real t = segment - std::floor(segment);
        const size_t i0 = (i1 + count - 1) % count;
        const size_t i2 = (i1 + 1) % count;
        const size_t i3 = (i1 + 2) % count;

        mCurrentEye = catmullRom(mWaypoints[i0].eye, mWaypoints[i1].eye, mWaypoints[i2].eye, mWaypoints[i3].eye, t);
        const Vector3 target = catmullRom(mWaypoints[i0].target, mWaypoints[i1].target, mWaypoints[i2].target, mWaypoints[i3].target, t);
        mCamera->lookAt(mCurrentEye, target, Vector3::UP);

        const Vector4 camPos(mCurrentEye.x(), mCurrentEye.y(), mCurrentEye.z(), 1.0f);
        if (mBooth6Mip0Mat != nullptr)
        {
            mBooth6Mip0Mat->setVector("gCameraPos", camPos);
        }
        if (mBooth6Mip1Mat != nullptr)
        {
            mBooth6Mip1Mat->setVector("gCameraPos", camPos);
        }
    }

    //--------------------------------------------------------------------------
    // 展台 1：非 32 对齐动态电子看板（61x37, kDynamic | kCPUWrite, rowPitch = 300）
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth1(Real t)
    {
        if (mBooth1Tex == nullptr)
        {
            return;
        }

        std::vector<uint8_t> padded(static_cast<size_t>(kBooth1RowPitch) * kBooth1Height, 0xCCu);
        mExpectedBooth1.resize(static_cast<size_t>(kBooth1Width) * kBooth1Height * 4u);

        const uint32_t barX = static_cast<uint32_t>(
            (0.5f + 0.42f * std::sin(t * 1.8f)) * static_cast<Real>(kBooth1Width - 1u));
        const uint32_t crossY = kBooth1Height / 2u;

        for (uint32_t y = 0; y < kBooth1Height; ++y)
        {
            uint8_t *rowPadded = padded.data() + static_cast<size_t>(y) * kBooth1RowPitch;
            uint8_t *rowTight = mExpectedBooth1.data() + static_cast<size_t>(y) * kBooth1Width * 4u;

            for (uint32_t x = 0; x < kBooth1Width; ++x)
            {
                uint8_t r = 20, g = 35, b = 55;

                // 2px 彩色边框：行距若错位，边框与竖直亮柱会立刻斜裂
                if (x < 2 || x >= kBooth1Width - 2 || y < 2 || y >= kBooth1Height - 2)
                {
                    r = 255; g = 180; b = 30;
                }
                else
                {
                    const int32_t dx = std::abs(static_cast<int32_t>(x) - static_cast<int32_t>(barX));
                    if (dx <= 2)
                    {
                        r = 40; g = 255; b = 220;
                    }
                    else if (dx <= 5)
                    {
                        r = 20; g = 130; b = 150;
                    }

                    // 十字准星
                    if (y == crossY || x == kBooth1Width / 2u)
                    {
                        r = 240; g = 70; b = 90;
                    }
                }

                writeRGBA(rowPadded + static_cast<size_t>(x) * 4u, r, g, b, 255u);
                writeRGBA(rowTight + static_cast<size_t>(x) * 4u, r, g, b, 255u);
            }
        }

        const TResult ret = mBooth1Tex->update(0, 0, TextureBox{}, padded.data(), kBooth1RowPitch, 0);
        if (T3D_FAILED(ret))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "TextureUpdateApp : Booth1 dynamic update failed (ret=%d) !", ret);
        }
    }

    //--------------------------------------------------------------------------
    // 展台 2：多 Mip 局部刷新双联屏（64x48, mipmaps=3, kStatic）
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth2(Real t)
    {
        if (mBooth2Tex == nullptr || mBooth2BaseMip0.empty() || mBooth2BaseMip1.empty())
        {
            return;
        }

        const uint32_t mip1W = kBooth2Width / 2u;
        const uint32_t patch1W = kBooth2PatchW / 2u;
        const uint32_t patch1H = kBooth2PatchH / 2u;

        auto uploadPatch = [&](uint32_t mip, uint32_t texW, uint32_t px, uint32_t py,
            uint32_t pw, uint32_t ph, const std::vector<uint8_t> &fullImg)
        {
            // 使用非紧凑 rowPitch（右侧补 20 字节哨兵）检验局部更新行距处理
            const uint32_t stride = pw * 4u + 20u;
            std::vector<uint8_t> buf(static_cast<size_t>(stride) * ph, 0xA5u);
            for (uint32_t row = 0; row < ph; ++row)
            {
                const uint8_t *src = fullImg.data() + (static_cast<size_t>(py + row) * texW + px) * 4u;
                std::memcpy(buf.data() + static_cast<size_t>(row) * stride, src, static_cast<size_t>(pw) * 4u);
            }
            const TextureBox box {px, py, 0, pw, ph, 1};
            return mBooth2Tex->update(mip, 0, box, buf.data(), stride, 0);
        };

        // 1) 恢复上一帧旧矩形区域到底图棋盘格（避免拖尾）
        if (mBooth2HasPrev)
        {
            for (uint32_t row = 0; row < kBooth2PatchH; ++row)
            {
                const size_t off = (static_cast<size_t>(mBooth2PrevY + row) * kBooth2Width + mBooth2PrevX) * 4u;
                std::memcpy(mExpectedBooth2Mip0.data() + off, mBooth2BaseMip0.data() + off, kBooth2PatchW * 4u);
            }
            for (uint32_t row = 0; row < patch1H; ++row)
            {
                const size_t off = (static_cast<size_t>(mBooth2PrevY / 2u + row) * mip1W + mBooth2PrevX / 2u) * 4u;
                std::memcpy(mExpectedBooth2Mip1.data() + off, mBooth2BaseMip1.data() + off, patch1W * 4u);
            }
            uploadPatch(0, kBooth2Width, mBooth2PrevX, mBooth2PrevY, kBooth2PatchW, kBooth2PatchH, mExpectedBooth2Mip0);
            uploadPatch(1, mip1W, mBooth2PrevX / 2u, mBooth2PrevY / 2u, patch1W, patch1H, mExpectedBooth2Mip1);
        }

        // 2) 计算偶数对齐的新矩形位置，使 mip 0 和 mip 1 严格对齐
        const Real angle = t * 1.3f;
        const Real cx = 0.5f * static_cast<Real>(kBooth2Width - kBooth2PatchW);
        const Real cy = 0.5f * static_cast<Real>(kBooth2Height - kBooth2PatchH);
        uint32_t nx = static_cast<uint32_t>(std::max<Real>(0.0f, cx + (cx - 2.0f) * std::cos(angle))) & ~1u;
        uint32_t ny = static_cast<uint32_t>(std::max<Real>(0.0f, cy + (cy - 2.0f) * std::sin(angle))) & ~1u;
        nx = std::min<uint32_t>(nx, (kBooth2Width - kBooth2PatchW) & ~1u);
        ny = std::min<uint32_t>(ny, (kBooth2Height - kBooth2PatchH) & ~1u);

        const uint8_t cr = static_cast<uint8_t>(128 + 120 * std::sin(t * 2.1f));
        const uint8_t cg = static_cast<uint8_t>(128 + 120 * std::sin(t * 2.1f + 2.09f));
        const uint8_t cb = static_cast<uint8_t>(128 + 120 * std::sin(t * 2.1f + 4.18f));

        for (uint32_t row = 0; row < kBooth2PatchH; ++row)
        {
            for (uint32_t col = 0; col < kBooth2PatchW; ++col)
            {
                const bool border = (row == 0 || row + 1 == kBooth2PatchH || col == 0 || col + 1 == kBooth2PatchW);
                uint8_t *dst = mExpectedBooth2Mip0.data() + (static_cast<size_t>(ny + row) * kBooth2Width + (nx + col)) * 4u;
                writeRGBA(dst, border ? 255 : cr, border ? 255 : cg, border ? 255 : cb, 255);
            }
        }
        for (uint32_t row = 0; row < patch1H; ++row)
        {
            for (uint32_t col = 0; col < patch1W; ++col)
            {
                const bool border = (row == 0 || row + 1 == patch1H || col == 0 || col + 1 == patch1W);
                uint8_t *dst = mExpectedBooth2Mip1.data() + (static_cast<size_t>(ny / 2u + row) * mip1W + (nx / 2u + col)) * 4u;
                writeRGBA(dst, border ? 255 : cr, border ? 255 : cg, border ? 255 : cb, 255);
            }
        }

        uploadPatch(0, kBooth2Width, nx, ny, kBooth2PatchW, kBooth2PatchH, mExpectedBooth2Mip0);
        uploadPatch(1, mip1W, nx / 2u, ny / 2u, patch1W, patch1H, mExpectedBooth2Mip1);

        mBooth2PrevX = nx;
        mBooth2PrevY = ny;
        mBooth2HasPrev = true;
    }

    //--------------------------------------------------------------------------
    // 展台 3：BC3 压缩拼图展板（64x64, mipmaps=2, E_PF_BC3_UNORM, 4x4 块对齐）
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth3(Real t)
    {
        if (mBooth3Tex == nullptr || !mBooth3Ok || mExpectedBooth3Mip0.empty())
        {
            return;
        }

        const int32_t step = static_cast<int32_t>(t / 0.5f);
        if (step == mBooth3Step)
        {
            return;
        }
        mBooth3Step = step;

        static const uint8_t kPalette[6][3] =
        {
            {255,  70,  70},
            { 70, 240, 110},
            { 70, 160, 255},
            {255, 220,  60},
            {230,  80, 255},
            { 60, 245, 235},
        };
        const uint8_t *c = kPalette[static_cast<size_t>(step) % 6u];

        // 4x4 块对齐区域：起点 (16, 12)，宽 8 高 8（2x2 个压缩块），另加一处游走拼图块
        const uint32_t bx0 = 16;
        const uint32_t by0 = 12;
        const uint32_t bw0 = 8;
        const uint32_t bh0 = 8;
        const uint32_t blockRowBytes0 = (bw0 / 4u) * 16u;
        const uint32_t paddedRowPitch0 = blockRowBytes0 + 16u; // 非紧凑块行距

        std::vector<uint8_t> patch0(static_cast<size_t>(paddedRowPitch0) * (bh0 / 4u), 0xEEu);
        for (uint32_t by = 0; by < bh0 / 4u; ++by)
        {
            for (uint32_t bx = 0; bx < bw0 / 4u; ++bx)
            {
                uint8_t blk[16];
                encodeBC3SolidBlock(blk, c[0], c[1], c[2], 255u);
                std::memcpy(patch0.data() + static_cast<size_t>(by) * paddedRowPitch0 + static_cast<size_t>(bx) * 16u, blk, 16u);

                const uint32_t dstBx = bx0 / 4u + bx;
                const uint32_t dstBy = by0 / 4u + by;
                const uint32_t mip0BlocksX = kBooth3Size / 4u;
                std::memcpy(mExpectedBooth3Mip0.data() + (static_cast<size_t>(dstBy) * mip0BlocksX + dstBx) * 16u, blk, 16u);
            }
        }

        const TextureBox box0 {bx0, by0, 0, bw0, bh0, 1};
        TResult ret0 = mBooth3Tex->update(0, 0, box0, patch0.data(), paddedRowPitch0, 0);

        // 同步刷新 mip 1（32x32 -> 8x8 块）的 4x4 块对齐区域 (8, 4, 0, 8, 8, 1)
        const uint32_t bx1 = 8;
        const uint32_t by1 = 4;
        const uint32_t bw1 = 8;
        const uint32_t bh1 = 8;
        std::vector<uint8_t> patch1(static_cast<size_t>(bw1 / 4u) * (bh1 / 4u) * 16u);
        for (uint32_t by = 0; by < bh1 / 4u; ++by)
        {
            for (uint32_t bx = 0; bx < bw1 / 4u; ++bx)
            {
                uint8_t blk[16];
                encodeBC3SolidBlock(blk, c[0], c[1], c[2], 255u);
                std::memcpy(patch1.data() + (static_cast<size_t>(by) * (bw1 / 4u) + bx) * 16u, blk, 16u);

                const uint32_t mip1BlocksX = (kBooth3Size / 2u) / 4u;
                const uint32_t dstBx = bx1 / 4u + bx;
                const uint32_t dstBy = by1 / 4u + by;
                std::memcpy(mExpectedBooth3Mip1.data() + (static_cast<size_t>(dstBy) * mip1BlocksX + dstBx) * 16u, blk, 16u);
            }
        }
        const TextureBox box1 {bx1, by1, 0, bw1, bh1, 1};
        TResult ret1 = mBooth3Tex->update(1, 0, box1, patch1.data(), (bw1 / 4u) * 16u, 0);

        if (T3D_FAILED(ret0) || T3D_FAILED(ret1))
        {
            mBooth3Ok = false;
            T3D_LOG_WARNING(LOG_TAG_APP,
                "TextureUpdateApp : Booth3 BC3 update unsupported on this backend (ret0=%d, ret1=%d), degrading !",
                ret0, ret1);
        }
    }

    //--------------------------------------------------------------------------
    // 展台 4：多层纹理数组广告牌（64x64, arraySize=3, mipmaps=2）
    // slice 0 永不写入；slice 1 局部波纹；slice 2 mip 1 整面渐变
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth4(Real t)
    {
        if (mBooth4Tex == nullptr || mExpectedBooth4Slice1.empty())
        {
            return;
        }

        // slice 1, mip 0 局部矩形 [12..52) x [12..52) 写入动态同心圆波纹
        const uint32_t px = 12, py = 12, pw = 40, ph = 40;
        const uint32_t rowPitch = pw * 4u + 12u; // 非紧凑行距
        std::vector<uint8_t> buf1(static_cast<size_t>(rowPitch) * ph, 0x77u);

        for (uint32_t row = 0; row < ph; ++row)
        {
            uint8_t *dstRow = buf1.data() + static_cast<size_t>(row) * rowPitch;
            for (uint32_t col = 0; col < pw; ++col)
            {
                const Real dx = static_cast<Real>(col) - static_cast<Real>(pw) * 0.5f;
                const Real dy = static_cast<Real>(row) - static_cast<Real>(ph) * 0.5f;
                const Real dist = std::sqrt(dx * dx + dy * dy);
                const Real wave = 0.5f + 0.5f * std::sin(dist * 0.55f - t * 4.5f);

                const uint8_t r = static_cast<uint8_t>(40.0f + 200.0f * wave);
                const uint8_t g = static_cast<uint8_t>(180.0f * (1.0f - 0.5f * wave));
                const uint8_t b = static_cast<uint8_t>(240.0f * (0.4f + 0.6f * wave));

                writeRGBA(dstRow + static_cast<size_t>(col) * 4u, r, g, b, 255u);
                writeRGBA(mExpectedBooth4Slice1.data() + (static_cast<size_t>(py + row) * kBooth4Size + (px + col)) * 4u, r, g, b, 255u);
            }
        }
        mBooth4Tex->update(0, 1, TextureBox{px, py, 0, pw, ph, 1}, buf1.data(), rowPitch, 0);

        // slice 2, mip 1（32x32）整面平滑色带渐变
        const uint32_t mip1Size = kBooth4Size / 2u;
        mExpectedBooth4Slice2Mip1.resize(static_cast<size_t>(mip1Size) * mip1Size * 4u);
        for (uint32_t y = 0; y < mip1Size; ++y)
        {
            for (uint32_t x = 0; x < mip1Size; ++x)
            {
                const Real u = static_cast<Real>(x) / static_cast<Real>(mip1Size - 1u);
                const Real v = static_cast<Real>(y) / static_cast<Real>(mip1Size - 1u);
                const uint8_t r = static_cast<uint8_t>(128.0f + 120.0f * std::sin(u * 3.14159f + t * 1.6f));
                const uint8_t g = static_cast<uint8_t>(128.0f + 120.0f * std::cos(v * 3.14159f - t * 1.2f));
                const uint8_t b = static_cast<uint8_t>(90.0f + 120.0f * u);
                writeRGBA(mExpectedBooth4Slice2Mip1.data() + (static_cast<size_t>(y) * mip1Size + x) * 4u, r, g, b, 255u);
            }
        }
        mBooth4Tex->update(1, 2, TextureBox{}, mExpectedBooth4Slice2Mip1.data(), mip1Size * 4u, 0);
    }

    //--------------------------------------------------------------------------
    // 展台 5：体积能量切片柱（32x32x16, kStatic, 自定义 rowPitch & depthPitch）
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth5(Real t)
    {
        // 动态切面上下往复扫描 w in [0.05, 0.95]
        const Real w = 0.5f + 0.45f * std::sin(t * 1.1f);
        if (mBooth5SliceXform != nullptr)
        {
            Vector3 pos = mBooth5SliceXform->getPosition();
            pos.y() = mBooth5BaseY + w * mBooth5Height;
            mBooth5SliceXform->setPosition(pos);
        }
        if (mBooth5SliceMat != nullptr)
        {
            mBooth5SliceMat->setVector("gParams", Vector4(w, 0.0f, 0.0f, 0.0f));
        }

        if (mBooth5Tex == nullptr || !mBooth5Ok || mExpectedBooth5.empty())
        {
            return;
        }

        // 每 0.4 秒更新一次核心区 TextureBox{8, 8, 4, 16, 16, 8}
        const int32_t step = static_cast<int32_t>(t / 0.4f);
        if (step == mBooth5Step)
        {
            return;
        }
        mBooth5Step = step;

        const uint32_t bx = 8, by = 8, bz = 4;
        const uint32_t bw = 16, bh = 16, bd = 8;
        const uint32_t rowPitch = bw * 4u + 24u;        // 非紧凑行距：88 字节
        const uint32_t depthPitch = rowPitch * bh + 64u; // 非紧凑切片距：1472 字节
        std::vector<uint8_t> volBuf(static_cast<size_t>(depthPitch) * bd, 0x99u);

        const Real phase = static_cast<Real>(step) * 0.7f;
        for (uint32_t dz = 0; dz < bd; ++dz)
        {
            uint8_t *slicePtr = volBuf.data() + static_cast<size_t>(dz) * depthPitch;
            for (uint32_t dy = 0; dy < bh; ++dy)
            {
                uint8_t *rowPtr = slicePtr + static_cast<size_t>(dy) * rowPitch;
                for (uint32_t dx = 0; dx < bw; ++dx)
                {
                    const bool frame = (dx == 0 || dx + 1 == bw || dy == 0 || dy + 1 == bh);
                    const uint8_t r = frame ? 255u : static_cast<uint8_t>(180 + 70 * std::sin(phase + dz * 0.5f));
                    const uint8_t g = frame ? 240u : static_cast<uint8_t>(120 + 120 * std::cos(phase + dz * 0.4f));
                    const uint8_t b = frame ? 80u  : static_cast<uint8_t>(40 + dz * 25u);

                    writeRGBA(rowPtr + static_cast<size_t>(dx) * 4u, r, g, b, 255u);

                    const size_t dstOff = ((static_cast<size_t>(bz + dz) * kBooth5Height + (by + dy)) * kBooth5Width + (bx + dx)) * 4u;
                    writeRGBA(mExpectedBooth5.data() + dstOff, r, g, b, 255u);
                }
            }
        }

        const TResult ret = mBooth5Tex->update(0, 0, TextureBox{bx, by, bz, bw, bh, bd}, volBuf.data(), rowPitch, depthPitch);
        if (T3D_FAILED(ret))
        {
            mBooth5Ok = false;
            T3D_LOG_WARNING(LOG_TAG_APP,
                "TextureUpdateApp : Booth5 Texture3D update unsupported on this backend (ret=%d), degrading !", ret);
        }
    }

    //--------------------------------------------------------------------------
    // 展台 6：动态环境反射金属球（Cubemap 64x64, mipmaps=2, kStatic）
    // face 4 (+Z) mip 0 移动亮斑；face 2 (+Y) mip 1 周期色温
    //--------------------------------------------------------------------------

    void TextureUpdateBehaviour::updateBooth6(Real t)
    {
        if (mBooth6Tex == nullptr || mBooth6BaseFace4.empty())
        {
            return;
        }

        const uint32_t spotSize = 14;
        auto uploadFace4Patch = [&](uint32_t px, uint32_t py)
        {
            const uint32_t rowPitch = spotSize * 4u + 16u;
            std::vector<uint8_t> buf(static_cast<size_t>(rowPitch) * spotSize, 0x55u);
            for (uint32_t row = 0; row < spotSize; ++row)
            {
                const uint8_t *src = mExpectedBooth6Face4Mip0.data() + (static_cast<size_t>(py + row) * kBooth6Size + px) * 4u;
                std::memcpy(buf.data() + static_cast<size_t>(row) * rowPitch, src, spotSize * 4u);
            }
            mBooth6Tex->update(0, 4, TextureBox{px, py, 0, spotSize, spotSize, 1}, buf.data(), rowPitch, 0);
        };

        if (mBooth6HasPrev)
        {
            for (uint32_t row = 0; row < spotSize; ++row)
            {
                const size_t off = (static_cast<size_t>(mBooth6PrevY + row) * kBooth6Size + mBooth6PrevX) * 4u;
                std::memcpy(mExpectedBooth6Face4Mip0.data() + off, mBooth6BaseFace4.data() + off, spotSize * 4u);
            }
            uploadFace4Patch(mBooth6PrevX, mBooth6PrevY);
        }

        const uint32_t maxCoord = kBooth6Size - spotSize - 2u;
        const uint32_t nx = 1u + static_cast<uint32_t>((0.5f + 0.45f * std::cos(t * 1.7f)) * static_cast<Real>(maxCoord));
        const uint32_t ny = 1u + static_cast<uint32_t>((0.5f + 0.45f * std::sin(t * 2.3f)) * static_cast<Real>(maxCoord));

        for (uint32_t row = 0; row < spotSize; ++row)
        {
            for (uint32_t col = 0; col < spotSize; ++col)
            {
                const Real dx = (static_cast<Real>(col) + 0.5f) / static_cast<Real>(spotSize) - 0.5f;
                const Real dy = (static_cast<Real>(row) + 0.5f) / static_cast<Real>(spotSize) - 0.5f;
                const Real d = std::sqrt(dx * dx + dy * dy);
                const uint8_t boost = static_cast<uint8_t>(std::max<Real>(0.0f, 1.0f - d * 2.0f) * 255.0f);
                const size_t off = (static_cast<size_t>(ny + row) * kBooth6Size + (nx + col)) * 4u;
                if (boost > 20)
                {
                    writeRGBA(mExpectedBooth6Face4Mip0.data() + off, 255u, std::max<uint8_t>(220u, boost), boost, 255u);
                }
                else
                {
                    std::memcpy(mExpectedBooth6Face4Mip0.data() + off, mBooth6BaseFace4.data() + off, 4u);
                }
            }
        }
        uploadFace4Patch(nx, ny);
        mBooth6PrevX = nx;
        mBooth6PrevY = ny;
        mBooth6HasPrev = true;

        // 每 0.4 秒更新一次 face 2 (+Y) mip 1（32x32）色温
        const int32_t step = static_cast<int32_t>(t / 0.4f);
        if (step != mBooth6Step)
        {
            mBooth6Step = step;
            const uint32_t m1 = kBooth6Size / 2u;
            mExpectedBooth6Face2Mip1.resize(static_cast<size_t>(m1) * m1 * 4u);
            const Real warm = 0.5f + 0.5f * std::sin(static_cast<Real>(step) * 0.8f);
            const uint8_t r = static_cast<uint8_t>(120.0f + 135.0f * warm);
            const uint8_t g = static_cast<uint8_t>(190.0f + 50.0f * warm);
            const uint8_t b = static_cast<uint8_t>(255.0f - 170.0f * warm);
            for (uint32_t i = 0; i < m1 * m1; ++i)
            {
                writeRGBA(mExpectedBooth6Face2Mip1.data() + static_cast<size_t>(i) * 4u, r, g, b, 255u);
            }
            mBooth6Tex->update(1, 2, TextureBox{}, mExpectedBooth6Face2Mip1.data(), m1 * 4u, 0);
        }
    }
}
