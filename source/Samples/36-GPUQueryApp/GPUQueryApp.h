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

#ifndef __GPU_QUERY_APP_H__
#define __GPU_QUERY_APP_H__

#include "../Common/SampleApp.h"
#include "GPUQueryShaders.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

/**
 * \brief 跨平台 GPU Queries（Occlusion / BinaryOcclusion / Timestamp）直观可视化与实时自检样例
 *
 * \remarks
 *   本样例仅依赖平台无关的 RHI 接口与四后端着色器（D3D11 / OpenGL4 / OpenGLES3 / Metal），
 *   通过顶部状态灯带、左侧单采样深度遮挡测试场景以及右侧实时遥测仪表盘直观验证 GPU 查询语义：
 *   - 顶部状态灯带：绿色=全部能力与查询自检通过，红色=存在失败项；右侧 6 枚分项 LED 分别对应
 *     [1] OCC (Counting 像素面积与单调性)、[2] BIN (BinaryOcclusion 0/1 域与一致性)、
 *     [3] DYN (动态目标 D 穿越遮挡墙实时响应)、[4] RNG (跨帧环形池复用/单调序/非阻塞哨兵)、
 *     [5] TS  (GPU Timestamp 轻/重负载实时耗时对比)、[6] NEG (非法调用与负例契约拦截)。
 *   - 左侧实时场景 (256x256 单采样 RGBA8 + D24S8)：前景不透明遮挡墙 + 4 个被查询目标
 *     (A 恒可见 64x64=4096px、B 恒全遮挡 0px、C 半遮挡 2048px、D 水平往返穿越遮挡墙且外框颜色
 *     由 GPU BinaryOcclusion 查询实时驱动)。
 *   - 右侧遥测面板：4 目标 Counting 柱状图 + Binary 0/1 指示灯、目标 D 120 帧实时样本波形图、
 *     GPU Timestamp Light vs Heavy 负载柱状对比与历史耗时曲线。
 *
 *   交互按键：
 *   - [Space]      : 暂停 / 恢复目标 D 自动巡游
 *   - [Left/Right] : 手动左右拖动目标 D 穿越遮挡墙
 *   - [A]          : 恢复目标 D 自动巡游
 *   - [Up/Down]    : 增减 Heavy Pass 渲染层数（2~32），实时观察 GPU Timestamp 耗时变化
 *   - [ESC]        : 退出
 *
 *   命令行参数：
 *   - --frames=N        : 跑满 N 帧后输出逐项自检汇总并退出（0=全过，非 0=有失败）
 *   - --dump-ppm=<path> : 退出前导出高分辨率可视化仪表盘与离屏场景合成图（PPM P6）
 *   - --paused          : 初始暂停动画
 */
class GPUQueryApp : public SampleWindowApp
{
public:
    GPUQueryApp();
    ~GPUQueryApp() override;

    TResult go(int32_t argc, char *argv[]) override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    bool pollEvents() override;

    void onPreRender() override;
    void onRender() override;
    void onPostRender() override;

private:
    static constexpr uint32_t kSceneW = 256u;
    static constexpr uint32_t kSceneH = 256u;
    static constexpr uint32_t kRingSlots = 8u;
    static constexpr uint32_t kHistoryLen = 120u;
    static constexpr uint32_t kCanvasW = 960u;
    static constexpr uint32_t kCanvasH = 600u;

    struct alignas(16) QueryCB
    {
        float tint[4];
        float params[4]; // x=workIters, y=time, z=offsetX, w=offsetY
    };

    struct FrameQuerySlot
    {
        Tiny3D::RHIQueryPtr occA;
        Tiny3D::RHIQueryPtr occB;
        Tiny3D::RHIQueryPtr occC;
        Tiny3D::RHIQueryPtr occD;
        Tiny3D::RHIQueryPtr occZero;
        Tiny3D::RHIQueryPtr binA;
        Tiny3D::RHIQueryPtr binB;
        Tiny3D::RHIQueryPtr binC;
        Tiny3D::RHIQueryPtr binD;
        Tiny3D::RHIQueryPtr tsLightBegin;
        Tiny3D::RHIQueryPtr tsLightEnd;
        Tiny3D::RHIQueryPtr tsHeavyBegin;
        Tiny3D::RHIQueryPtr tsHeavyEnd;

        bool     inFlight      {false};
        bool     resolved      {false};
        uint64_t issuedFrame   {0};
        float    targetDX      {24.0f};
        uint32_t heavyLayers   {12u};

        uint64_t serialOccA    {0};
        uint64_t serialBinD    {0};
        uint64_t serialTsHeavy {0};
    };

    struct CheckStatus
    {
        bool occOk  {true};
        bool binOk  {true};
        bool dynOk  {true};
        bool ringOk {true};
        bool tsOk   {true};
        bool negOk  {true};

        uint64_t occResolvedCount  {0};
        uint64_t binResolvedCount  {0};
        uint64_t tsResolvedCount   {0};
        uint64_t dynMinSamples     {UINT64_MAX};
        uint64_t dynMaxSamples     {0};
        uint64_t tsHeavyGreaterCnt {0};
        uint64_t totalPass         {0};
        uint64_t totalFail         {0};

        bool allOk() const
        {
            return occOk && binOk && dynOk && ringOk && tsOk && negOk;
        }
    };

    void parseArgs(int32_t argc, char *argv[]);
    bool initResources();
    void releaseResources();
    void runNegativeContractTests(Tiny3D::RHIContext *ctx);
    void pollQueryRing(Tiny3D::RHIContext *ctx, bool waitAll);
    void renderOffscreenScene(Tiny3D::RHIContext *ctx, FrameQuerySlot *slot);
    void renderTimestampWorkload(Tiny3D::RHIContext *ctx, FrameQuerySlot &slot);
    void renderDashboard(Tiny3D::RHIContext *ctx);
    void updateWindowTitle();
    bool dumpDashboardPPM(const String &path) const;

private:
    Tiny3D::RenderTargetPtr       mWindowRT;

    // 单采样深度遮挡测试离屏目标（256x256 RGBA8 + D24S8）
    Tiny3D::RenderTexturePtr      mSceneColorRT;
    Tiny3D::RenderTexturePtr      mSceneDepthRT;
    Tiny3D::RenderTargetPtr       mSceneTarget;

    // GPU Timestamp 负载对比离屏目标（256x256 RGBA8）
    Tiny3D::RenderTexturePtr      mWorkColorRT;
    Tiny3D::RenderTargetPtr       mWorkTarget;

    // 管线与几何资源
    Tiny3D::GPUQueryShaderSet     mShaders;
    Tiny3D::VertexDeclarationPtr  mVertexDecl;
    Tiny3D::BlendStatePtr         mBlend;
    Tiny3D::BlendStatePtr         mBlendAdd;
    Tiny3D::RasterizerStatePtr    mRaster;
    Tiny3D::DepthStencilStatePtr  mDepthOff;
    Tiny3D::DepthStencilStatePtr  mDepthWrite;
    Tiny3D::DepthStencilStatePtr  mDepthTestOnly;
    Tiny3D::SamplerStatePtr       mPointSampler;
    Tiny3D::ConstantBufferPtr     mCBs[16];

    Tiny3D::VertexBufferPtr       mVbWall;
    Tiny3D::VertexBufferPtr       mVbTargetA;
    Tiny3D::VertexBufferPtr       mVbTargetB;
    Tiny3D::VertexBufferPtr       mVbTargetC;
    Tiny3D::VertexBufferPtr       mVbTargetD;
    Tiny3D::VertexBufferPtr       mVbTargetBOutline;
    Tiny3D::VertexBufferPtr       mVbTargetDOutline;
    Tiny3D::VertexBufferPtr       mVbWorkQuad;
    Tiny3D::VertexBufferPtr       mVbSceneBlit;
    Tiny3D::VertexBufferPtr       mVbHudDynamic;
    uint32_t                      mHudDynamicMaxVerts {0};

    // 跨帧环形查询池
    std::array<FrameQuerySlot, kRingSlots> mRing {};
    uint32_t                      mNextSlotIdx {0};

    // 最新读回到的 GPU 查询指标
    uint64_t                      mLatestOccA    {0};
    uint64_t                      mLatestOccB    {0};
    uint64_t                      mLatestOccC    {0};
    uint64_t                      mLatestOccD    {0};
    uint64_t                      mLatestOccZero {0};
    uint64_t                      mLatestBinA    {0};
    uint64_t                      mLatestBinB    {0};
    uint64_t                      mLatestBinC    {0};
    uint64_t                      mLatestBinD    {0};
    double                        mLatestLightMs {0.0};
    double                        mLatestHeavyMs {0.0};
    uint64_t                      mLatestTsLightBegin {0};
    uint64_t                      mLatestTsLightEnd   {0};
    uint64_t                      mLatestTsHeavyBegin {0};
    uint64_t                      mLatestTsHeavyEnd   {0};

    // 最近 120 帧滚动波形历史
    std::array<float, kHistoryLen> mHistOccD {};
    std::array<float, kHistoryLen> mHistLightMs {};
    std::array<float, kHistoryLen> mHistHeavyMs {};
    uint32_t                       mHistHead  {0};
    uint32_t                       mHistCount {0};

    // 可选离屏场景 CPU 快照（仅用于 --dump-ppm 导出）
    Tiny3D::ReadbackHandle        mSceneSnapHandle {};
    std::vector<uint8_t>          mLatestSceneCpu;

    // 能力探测结果
    bool                          mSupportsOcclusion {false};
    bool                          mSupportsBinary    {false};
    bool                          mSupportsTimestamp {false};
    bool                          mSupportsReadback  {false};

    // 交互与运行状态
    bool                          mReady       {false};
    bool                          mNegDone     {false};
    bool                          mPaused      {false};
    bool                          mAutoMoveD   {true};
    float                         mTargetDX    {24.0f};
    uint32_t                      mHeavyLayers {12u};
    float                         mAnimTime    {0.0f};

    CheckStatus                   mStatus {};
    uint32_t                      mMaxFrames      {0};
    uint32_t                      mRenderedFrames {0};
    String                        mDumpPpmPath;
    TResult                       mExitCode {Tiny3D::T3D_OK};

    std::chrono::steady_clock::time_point mLastFrameTime {};
    std::chrono::steady_clock::time_point mLastTitleUpdateTime {};
};

#endif /*__GPU_QUERY_APP_H__*/
