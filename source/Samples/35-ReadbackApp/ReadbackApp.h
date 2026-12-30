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

#ifndef __READBACK_APP_H__
#define __READBACK_APP_H__

#include "../Common/SampleApp.h"
#include "ReadbackShaders.h"

#include <chrono>
#include <cstdint>
#include <vector>

/**
 * \brief 跨平台 GPU 异步读回（map/unmap）直观可视化与实时自检样例
 *
 * \remarks
 *   画面四象限 + 顶部状态灯带：
 *   - 顶部状态灯带：绿色=全部读回校验通过，红色=存在不匹配；右侧 6 枚分项状态灯分别对应
 *     [1] 整帧非对齐 RT 读回、[2] 局部 ROI 逐字节一致、[3] 同 RT 双快照逆序消费、
 *     [4] MSAA 4x Resolve 读回、[5] 线性 VB/IB/动态 CB 读回、[6] 负例契约拦截。
 *   - 左上象限 (Q1)：实时 GPU 渲染的 257x193 非对齐尺寸离屏 RenderTexture（旋转六叶风车 +
 *     亮金菱形 + 四角锚点色块 + 巡游 ROI 框）。
 *   - 右上象限 (Q2)：GPU -> map() -> unmap() -> CPU 逐像素校验并执行实时 Sobel 边缘检测/扫描线
 *     叠加 + 十字准星 -> updateTexture() 回传显示的真实读回镜像画面。
 *   - 左下象限 (Q3)：同一 128x96 RT 帧内两次清屏+绘制分别 map()、帧后逆序 unmap() 的双快照
 *     并排显示（左：Snap #1 暖红底金星；右：Snap #2 青蓝底品红菱形，证明互不覆盖）。
 *   - 右下象限 (Q4)：左半为巡游 ROI (96x72) 局部区域放大镜读回（与整帧对应区域 100% 字节一致），
 *     右半为 128x96 MSAA 4x Resolve 抗锯齿读回结果。
 *
 *   交互按键：
 *   - [Space]  : 暂停 / 恢复动画
 *   - [方向键] : 手动移动局部 ROI 放大镜位置
 *   - [A]      : 恢复 ROI 自动巡游
 *   - [I]      : 切换右上象限 CPU 滤镜（半屏 Sobel 对比 / 全屏 Sobel 边缘检测 / 原图+准星）
 *   - [ESC]    : 退出
 *
 *   命令行参数：
 *   - --frames=N        : 跑满 N 帧后输出逐项自检汇总并退出（0=全过，非 0=有失败）
 *   - --dump-ppm=<path> : 退出前把最新一帧 CPU 读回的 2x2 验证拼图导出为 PPM 图像
 *   - --paused          : 初始暂停动画
 */
class ReadbackApp : public SampleWindowApp
{
public:
    ReadbackApp();
    ~ReadbackApp() override;

    TResult go(int32_t argc, char *argv[]) override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    bool pollEvents() override;

    void onPreRender() override;
    void onRender() override;
    void onPostRender() override;

private:
    struct alignas(16) DemoCB
    {
        float tint[4];
        float params[4];
    };

    enum class CpuEffectMode : uint32_t
    {
        kSplitSobel = 0,
        kFullSobel  = 1,
        kRawCross   = 2,
    };

    struct CheckStatus
    {
        bool fullOk   {true};
        bool roiOk    {true};
        bool snapOk   {true};
        bool msaaOk   {true};
        bool linearOk {true};
        bool negOk    {true};

        uint64_t totalPass {0};
        uint64_t totalFail {0};

        bool allOk() const
        {
            return fullOk && roiOk && snapOk && msaaOk && linearOk && negOk;
        }
    };

    void parseArgs(int32_t argc, char *argv[]);
    bool initResources();
    void releaseResources();
    void updateWindowTitle();
    bool dumpCompositePPM(const String &path) const;

private:
    static constexpr uint32_t kLiveW = 257u;   ///< 刻意取非 4 字节对齐宽度验证行步距去填充
    static constexpr uint32_t kLiveH = 193u;
    static constexpr uint32_t kRoiW  = 96u;
    static constexpr uint32_t kRoiH  = 72u;
    static constexpr uint32_t kSnapW = 128u;
    static constexpr uint32_t kSnapH = 96u;
    static constexpr uint32_t kMsaaW = 128u;
    static constexpr uint32_t kMsaaH = 96u;

    Tiny3D::RenderTargetPtr       mWindowRT;

    // 离屏可读回 RenderTexture（带 kCPURead）
    Tiny3D::RenderTexturePtr      mLiveRT;
    Tiny3D::RenderTargetPtr       mLiveTarget;
    Tiny3D::RenderTexturePtr      mSnapRT;
    Tiny3D::RenderTargetPtr       mSnapTarget;
    Tiny3D::RenderTexturePtr      mMsaaRT;
    Tiny3D::RenderTargetPtr       mMsaaTarget;

    // CPU 加工后回传显示的 2D 纹理（PixelBuffer2DDesc 生命周期须长于对应 PixelBuffer2D）
    Tiny3D::PixelBuffer2DDesc     mDispMirrorDesc {};
    Tiny3D::PixelBuffer2DPtr      mDispMirror;
    Tiny3D::PixelBuffer2DDesc     mDispSnap1Desc {};
    Tiny3D::PixelBuffer2DPtr      mDispSnap1;
    Tiny3D::PixelBuffer2DDesc     mDispSnap2Desc {};
    Tiny3D::PixelBuffer2DPtr      mDispSnap2;
    Tiny3D::PixelBuffer2DDesc     mDispRoiDesc {};
    Tiny3D::PixelBuffer2DPtr      mDispRoi;
    Tiny3D::PixelBuffer2DDesc     mDispMsaaDesc {};
    Tiny3D::PixelBuffer2DPtr      mDispMsaa;

    // 线性缓冲读回验证资源（非对齐 VB、IB、动态 CB 与无权限对照 VB）
    std::vector<uint8_t>          mVerifyVbData;
    std::vector<uint8_t>          mVerifyIbData;
    std::vector<uint8_t>          mVerifyCbV1;
    std::vector<uint8_t>          mVerifyCbV2;
    Tiny3D::VertexBufferPtr       mVerifyVb;
    Tiny3D::IndexBufferPtr        mVerifyIb;
    Tiny3D::ConstantBufferPtr     mVerifyCbSrc;
    Tiny3D::ConstantBufferPtr     mVerifyCb;
    Tiny3D::VertexBufferPtr       mVerifyNoReadVb;

    // 管线与绘制几何
    Tiny3D::ReadbackShaderSet     mShaders;
    Tiny3D::VertexDeclarationPtr  mSolidDecl;
    Tiny3D::VertexDeclarationPtr  mSpinDecl;
    Tiny3D::BlendStatePtr         mBlend;
    Tiny3D::RasterizerStatePtr    mRaster;
    Tiny3D::DepthStencilStatePtr  mDepthOff;
    Tiny3D::SamplerStatePtr       mLinearSampler;
    Tiny3D::SamplerStatePtr       mPointSampler;
    Tiny3D::ConstantBufferPtr     mCBs[16];

    Tiny3D::VertexBufferPtr       mStatusBarVB;
    Tiny3D::VertexBufferPtr       mLedVBs[6];
    Tiny3D::VertexBufferPtr       mQ1VB;
    Tiny3D::VertexBufferPtr       mQ2VB;
    Tiny3D::VertexBufferPtr       mQ3LeftVB;
    Tiny3D::VertexBufferPtr       mQ3RightVB;
    Tiny3D::VertexBufferPtr       mQ4LeftVB;
    Tiny3D::VertexBufferPtr       mQ4RightVB;
    Tiny3D::VertexBufferPtr       mBorderVBs[4];

    Tiny3D::VertexBufferPtr       mPinwheelVB;
    uint32_t                      mPinwheelVertCount {0};
    Tiny3D::VertexBufferPtr       mDiamondVB;
    Tiny3D::VertexBufferPtr       mWhiteDiamondVB;
    Tiny3D::VertexBufferPtr       mStarVB;
    uint32_t                      mStarVertCount {0};
    Tiny3D::VertexBufferPtr       mCornerTLVB;
    Tiny3D::VertexBufferPtr       mCornerTRVB;
    Tiny3D::VertexBufferPtr       mCornerBLVB;
    Tiny3D::VertexBufferPtr       mCornerBRVB;
    Tiny3D::VertexBufferPtr       mRoiBoxVB;

    // 本帧待消费的 Readback 票据
    Tiny3D::ReadbackHandle        mHFull {};
    Tiny3D::ReadbackHandle        mHRoi {};
    Tiny3D::ReadbackHandle        mHSnap1 {};
    Tiny3D::ReadbackHandle        mHSnap2 {};
    Tiny3D::ReadbackHandle        mHMsaa {};
    Tiny3D::ReadbackHandle        mHVbSlice {};
    Tiny3D::ReadbackHandle        mHVbTail {};
    Tiny3D::ReadbackHandle        mHIbSlice {};
    Tiny3D::ReadbackHandle        mHCbV1 {};
    Tiny3D::ReadbackHandle        mHCbV2 {};
    Tiny3D::ReadbackHandle        mHEarlyNeg {};

    // 最新一帧 CPU 读回缓冲（用于窗口显示与 --dump-ppm 导出）
    std::vector<uint8_t>          mLatestLiveCpu;
    std::vector<uint8_t>          mLatestMirrorCpu;
    std::vector<uint8_t>          mLatestSnap1Cpu;
    std::vector<uint8_t>          mLatestSnap2Cpu;
    std::vector<uint8_t>          mLatestRoiCpu;
    std::vector<uint8_t>          mLatestMsaaCpu;

    uint32_t                      mRoiX {80u};
    uint32_t                      mRoiY {60u};
    uint32_t                      mRecordedRoiX {80u};
    uint32_t                      mRecordedRoiY {60u};
    bool                          mAutoRoi {true};
    bool                          mPaused {false};
    CpuEffectMode                 mEffectMode {CpuEffectMode::kSplitSobel};

    bool                          mReady {false};
    bool                          mReadbackSupported {false};
    bool                          mIsOpenGL {false};
    bool                          mNegTestsDone {false};
    CheckStatus                   mStatus {};

    uint32_t                      mMaxFrames {0};
    uint32_t                      mRenderedFrames {0};
    float                         mAnimTime {0.4f};
    String                        mDumpPpmPath;
    TResult                       mExitCode {Tiny3D::T3D_OK};

    std::chrono::steady_clock::time_point mLastFrameTime {};
    std::chrono::steady_clock::time_point mLastTitleUpdateTime {};
};

#endif /*__READBACK_APP_H__*/
