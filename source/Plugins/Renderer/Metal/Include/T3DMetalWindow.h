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


#ifndef __T3D_METAL_WINDOW_H__
#define __T3D_METAL_WINDOW_H__


#include "T3DMetalPrerequisites.h"


namespace Tiny3D
{
    class T3D_METALRENDERER_API MetalWindow : public RHIRenderWindow
    {
    public:
        /// 窗口 MSAA 颜色附件与单采样 Drawable 之间的内容同步状态
        enum class ColorSyncState : uint32_t
        {
            kSynced = 0,                ///< 二者内容一致或未写入
            kMsaaNewerThanDrawable,     ///< MSAA 颜色纹理已更新，present 或读取窗口前需 Resolve 至 Drawable
            kDrawableNewerThanMsaa,     ///< Blit 直接更新了 Drawable，重入 MSAA Load 前需先同步至 MSAA 颜色纹理
        };

        static MetalWindowPtr create(RenderWindow *renderWindow, void *device);

        ~MetalWindow() override;

        TResult swapBuffers() override;

        TResult resize(uint32_t w, uint32_t h) override;

        void *getNativeObject() const override;

        void *getLayer() const;

        void *getNSWindow() const;

        void *acquireDrawable();

        void *getDrawable() const;

        void releaseDrawable();

        /// 在帧边界（beginRender）提交主线程发布的最新几何到 CAMetalLayer；若窗口暂停取帧返回 false
        bool commitPendingResizeForFrame(bool &outSizeChanged, bool &outScaleChanged);

        /// 主线程主动刷新当前 NSView.bounds / backingScaleFactor / convertRectToBacking
        void refreshBackingMetrics();

        /// 通知窗口当前是否处于帧录制期间（帧内收到的通知仅发布 pending，在安全帧边界切换）
        void setFrameActiveHint(bool active);

        /// 设置并读回 macOS CAMetalLayer.displaySyncEnabled（VSync）
        void setVsyncEnabled(bool enabled);
        bool isVsyncEnabled() const;
        bool getRequestedVsync() const;

        uint32_t getWidth() const;
        uint32_t getHeight() const;
        uint32_t getLogicalWidth() const;
        uint32_t getLogicalHeight() const;
        float getBackingScaleFactor() const;
        uint64_t getGeometryGeneration() const;
        bool isPaused() const;

        uint32_t getRequestedSampleCount() const { return mRequestedSampleCount; }
        uint32_t getEffectiveSampleCount() const { return (mMSAA.Count > 0) ? mMSAA.Count : 1u; }

        /// 窗口专属持久 Private MSAA 颜色与深度模板附件
        void *getMsaaColorTexture() const;
        void setMsaaColorTexture(void *tex);
        void *getDepthStencilTexture() const;
        void setDepthStencilTexture(void *tex);
        void clearOwnedAttachments();

        ColorSyncState getColorSyncState() const;
        void setColorSyncState(ColorSyncState state);

        uint64_t getRefreshCount() const;
        uint64_t getBackingChangeCount() const;

    protected:
        MetalWindow();

        TResult init(RenderWindow *renderWindow, void *device);

        void refreshMetricsInternal(bool hasRequestedSize, uint32_t reqW, uint32_t reqH,
            bool fromBackingNotification);

        struct Impl;
        Impl        *mImpl {nullptr};
        uint32_t    mWidth {0};
        uint32_t    mHeight {0};
        uint32_t    mRequestedSampleCount {1};
    };
}


#endif  /*__T3D_METAL_WINDOW_H__*/
