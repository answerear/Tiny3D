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

#ifndef __RESIZE_WINDOW_APP_H__
#define __RESIZE_WINDOW_APP_H__

#include "../Common/SampleApp.h"
#include "ResizeWindowShaders.h"

#include <chrono>

/**
 * \brief 全平台统一可视化 Sample：验证离屏 RenderTarget 动态缩放、窗口实时 Resize/DPI、
 *        窗口 MSAA 跨 Pass Load + 持久深度遮挡以及高 DPI 逻辑坐标 Scissor 裁剪。
 *
 * \remarks
 *   画面布局：
 *   - 左半屏（深绿面板）：1x 离屏 RenderTarget（颜色+深度）实时在多档分辨率间动态
 *     resizeRenderTarget（默认 160x120 <-> 641x359 每 2.5 秒自动切换），并采样显示到左半屏，
 *     可直观对比低分锯齿与高分锐利切换，验证底层纹理重建与视图缓存失效。
 *   - 右半屏（深蓝面板）：窗口 MSAA 跨 Pass 持久化渲染：
 *     Pass 1 清屏绘制远端五叶星(z=0.55)与近端金色菱形(z=0.25) ->
 *     中途切离窗口渲染左半屏离屏 RT ->
 *     Pass 2 不清屏重入窗口，以中间深度(z=0.40)绘制旋转青色光带：
 *     肉眼可见青色光带穿过金色菱形背面并遮挡远端五叶星，同时斜边具备平滑 MSAA 抗锯齿。
 *   - 右下角（亮橙色条）：按逻辑像素提交的 Scissor 裁剪验证块，用于检验高 DPI/Retina 换算。
 *
 *   交互按键：
 *   - 拖拽窗口边框 / 最大化 / 最小化恢复：实时验证窗口动态 Resize 与零尺寸暂停恢复
 *   - [R]：立即在 160x120 <-> 641x359 之间手动切换离屏 RT 分辨率
 *   - [C]：在 4 档离屏分辨率（160x120 / 320x240 / 641x359 / 800x600）间循环切换
 *   - [P]：暂停 / 恢复离屏 RT 自动切换
 *   - [M]：开关右下角 Scissor 验证块
 *   - [ESC]：退出
 */
class ResizeWindowApp : public SampleWindowApp
{
public:
    ResizeWindowApp();
    ~ResizeWindowApp() override;

    TResult go(int32_t argc, char *argv[]) override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;
    void applicationWillTerminate() override;
    bool pollEvents() override;

    void onPreRender() override;
    void onRender() override;
    void onPostRender() override;

private:
    struct OffscreenPreset
    {
        uint32_t width;
        uint32_t height;
    };

    struct alignas(16) DemoCB
    {
        float tint[4];
        float params[4];
    };

    void parseArgs(int32_t argc, char *argv[]);
    bool initResources();
    void releaseResources();
    void applyOffscreenResize(Tiny3D::RHIContext *ctx, uint32_t width, uint32_t height);
    void updateWindowTitle();

private:
    Tiny3D::RenderTargetPtr          mWindowRT;
    Tiny3D::RenderTexturePtr         mOffColor;
    Tiny3D::RenderTexturePtr         mOffDepth;
    Tiny3D::RenderTargetPtr          mOffRT;

    Tiny3D::ResizeWindowShaderSet    mShaders;
    Tiny3D::VertexDeclarationPtr     mSolidDecl;
    Tiny3D::VertexDeclarationPtr     mSpinDecl;

    Tiny3D::BlendStatePtr            mBlend;
    Tiny3D::RasterizerStatePtr       mRaster;
    Tiny3D::RasterizerStatePtr       mRasterScissor;
    Tiny3D::DepthStencilStatePtr     mDepthOff;
    Tiny3D::DepthStencilStatePtr     mDepthLessEq;
    Tiny3D::SamplerStatePtr          mPointSampler;
    Tiny3D::ConstantBufferPtr        mCBs[8];

    Tiny3D::VertexBufferPtr          mLeftPanelVB;
    Tiny3D::VertexBufferPtr          mRightPanelVB;
    Tiny3D::VertexBufferPtr          mDividerVB;
    Tiny3D::VertexBufferPtr          mScissorOverlayVB;
    Tiny3D::VertexBufferPtr          mStarVB;
    Tiny3D::VertexBufferPtr          mShieldVB;
    Tiny3D::VertexBufferPtr          mRibbonVB;
    uint32_t                         mStarVertCount {0};

    bool                             mReady {false};
    bool                             mAutoResize {true};
    bool                             mShowScissorBox {true};
    uint32_t                         mPresetIndex {0};
    uint32_t                         mCurrentOffW {160u};
    uint32_t                         mCurrentOffH {120u};
    uint32_t                         mPendingOffW {160u};
    uint32_t                         mPendingOffH {120u};
    bool                             mHasPendingOffResize {false};
    uint64_t                         mResizeCount {0};

    uint32_t                         mMaxFrames {0};
    uint32_t                         mRenderedFrames {0};
    uint32_t                         mLastTitleWinW {0};
    uint32_t                         mLastTitleWinH {0};
    uint64_t                         mLastTitleResizeCount {UINT64_MAX};
    bool                             mTitleDirty {true};

    std::chrono::steady_clock::time_point mStartTime {};
    std::chrono::steady_clock::time_point mLastAutoToggleTime {};
    std::chrono::steady_clock::time_point mLastTitleUpdateTime {};
};

#endif /*__RESIZE_WINDOW_APP_H__*/
