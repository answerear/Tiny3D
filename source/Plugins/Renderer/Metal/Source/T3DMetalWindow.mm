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


#include "T3DMetalWindow.h"
#include "T3DMetalError.h"

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#if !__has_feature(objc_arc)
#error "T3DMetalWindow.mm must be compiled with ARC (-fobjc-arc)"
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <vector>


namespace Tiny3D
{
    namespace
    {
        uint32_t RoundToPositiveU32(CGFloat v)
        {
            if (!(v > 0.0) || !std::isfinite(static_cast<double>(v)))
            {
                return 0u;
            }
            const long long rounded = llround(static_cast<double>(v));
            return (rounded > 0) ? static_cast<uint32_t>(rounded) : 1u;
        }

        bool ApproxEqualU32(uint32_t a, uint32_t b, uint32_t tol = 1u)
        {
            const int64_t diff = static_cast<int64_t>(a) - static_cast<int64_t>(b);
            return std::llabs(diff) <= static_cast<int64_t>(tol);
        }

        uint32_t SelectSupportedSampleCount(id<MTLDevice> device, uint32_t requested)
        {
            const uint32_t req = (requested == 0u) ? 1u : requested;
            if (req <= 1u || device == nil)
            {
                return 1u;
            }

            if ([device supportsTextureSampleCount:req])
            {
                return req;
            }

            static const uint32_t kCandidates[] = { 8u, 4u, 2u, 1u };
            for (uint32_t candidate : kCandidates)
            {
                if (candidate <= req && (candidate == 1u || [device supportsTextureSampleCount:candidate]))
                {
                    return candidate;
                }
            }
            return 1u;
        }
    }

    struct MetalWindow::Impl
    {
        struct ObserverGuard
        {
            std::mutex      mutex;
            bool            alive {true};
            MetalWindow    *owner {nullptr};
        };

        struct MetricsSnapshot
        {
            uint32_t    pixelWidth {0};
            uint32_t    pixelHeight {0};
            uint32_t    logicalWidth {0};
            uint32_t    logicalHeight {0};
            float       backingScale {1.0f};
            bool        paused {false};
            uint64_t    generation {0};
        };

        __weak NSWindow                *nsWindow {nil};
        CAMetalLayer                   *layer {nil};
        id<CAMetalDrawable>             drawable {nil};
        id<MTLTexture>                  msaaColorTex {nil};
        id<MTLTexture>                  depthStencilTex {nil};
        ColorSyncState                  colorSyncState {ColorSyncState::kSynced};

        mutable std::mutex              metricsMutex;
        MetricsSnapshot                 pendingMetrics {};
        MetricsSnapshot                 activeMetrics {};
        uint32_t                        committedFramePixelW {0};
        uint32_t                        committedFramePixelH {0};
        float                           committedFrameScale {0.0f};
        bool                            frameActiveHint {false};
        bool                            requestedVsync {false};
        bool                            actualVsync {false};
        uint64_t                        refreshCount {0};
        uint64_t                        backingChangeCount {0};

        std::shared_ptr<ObserverGuard>  observerGuard {std::make_shared<ObserverGuard>()};
        std::vector<id<NSObject>>       observerTokens;
    };

    //--------------------------------------------------------------------------

    MetalWindowPtr MetalWindow::create(RenderWindow *renderWindow, void *device)
    {
        MetalWindowPtr window = T3D_NEW MetalWindow();
        if (window != nullptr && T3D_FAILED(window->init(renderWindow, device)))
        {
            window = nullptr;
        }
        return window;
    }

    //--------------------------------------------------------------------------

    MetalWindow::MetalWindow()
        : mImpl(new Impl())
    {
        if (mImpl != nullptr && mImpl->observerGuard != nullptr)
        {
            mImpl->observerGuard->owner = this;
        }
    }

    //--------------------------------------------------------------------------

    MetalWindow::~MetalWindow()
    {
        if (mImpl != nullptr)
        {
            // 先置位失效守卫，再从 NSNotificationCenter 移除本窗口全部观察者，防止回调访问已释放对象
            if (mImpl->observerGuard != nullptr)
            {
                std::lock_guard<std::mutex> lock(mImpl->observerGuard->mutex);
                mImpl->observerGuard->alive = false;
                mImpl->observerGuard->owner = nullptr;
            }

            NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
            for (id<NSObject> token : mImpl->observerTokens)
            {
                if (token != nil)
                {
                    [center removeObserver:token];
                }
            }
            mImpl->observerTokens.clear();

            mImpl->msaaColorTex = nil;
            mImpl->depthStencilTex = nil;
            mImpl->drawable = nil;
            mImpl->layer = nil;
            mImpl->nsWindow = nil;
            delete mImpl;
            mImpl = nullptr;
        }
    }

    //--------------------------------------------------------------------------

    TResult MetalWindow::init(RenderWindow *renderWindow, void *device)
    {
        TResult ret = T3D_OK;

        do
        {
            if (renderWindow == nullptr || device == nullptr)
            {
                ret = T3D_ERR_INVALID_POINTER;
                break;
            }

            SysWMInfo info {};
            if (!renderWindow->getSystemInfo(info) || info.window == nullptr)
            {
                ret = T3D_ERR_METAL_LAYER;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "Failed to get Cocoa NSWindow from RenderWindow !");
                break;
            }

            NSWindow *nsWindow = (__bridge NSWindow *)info.window;
            NSView *view = nsWindow.contentView;
            if (view == nil)
            {
                ret = T3D_ERR_METAL_LAYER;
                T3D_LOG_ERROR(LOG_TAG_METALRENDERER, "NSWindow contentView is nil !");
                break;
            }

            id<MTLDevice> mtlDevice = (__bridge id<MTLDevice>)device;
            const RenderWindowDesc &desc = renderWindow->getDescriptor();

            // 1. 按设备能力选择窗口实际生效的 MSAA 样本数，并写回基类 RHIRenderWindow::mMSAA
            const uint32_t requestedSamples = (desc.MSAA.Count == 0u) ? 1u : desc.MSAA.Count;
            const uint32_t actualSamples = SelectSupportedSampleCount(mtlDevice, requestedSamples);
            mRequestedSampleCount = requestedSamples;
            mMSAA.Count = actualSamples;
            mMSAA.Quality = 0;

            // 2. 创建并配置 CAMetalLayer（Drawable 始终单采样，关闭 framebufferOnly 以便 blit 与采集）
            CAMetalLayer *layer = [CAMetalLayer layer];
            layer.device = mtlDevice;
            layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            layer.framebufferOnly = NO;
            layer.opaque = YES;

            mImpl->requestedVsync = desc.IsVsync;
            if (@available(macOS 10.13, *))
            {
                layer.displaySyncEnabled = desc.IsVsync ? YES : NO;
                mImpl->actualVsync = (layer.displaySyncEnabled == YES);
            }
            else
            {
                mImpl->actualVsync = desc.IsVsync;
            }

            view.wantsLayer = YES;
            view.layer = layer;

            mImpl->nsWindow = nsWindow;
            mImpl->layer = layer;

            // 3. 统一主线程刷新：按 NSView.bounds / backingScaleFactor / convertRectToBacking 同步物理尺寸
            refreshMetricsInternal(false, 0u, 0u, false);

            // 4. 按窗口注册 Cocoa 几何与 DPI 通知观察者（block 直接值拷贝局部变量，绝不捕获临时 lambda 闭包）
            NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
            std::shared_ptr<Impl::ObserverGuard> guardShared = mImpl->observerGuard;

            auto addObserver = [&center, nsWindow, &guardShared, this](NSNotificationName name, bool isBackingChange) {
                std::weak_ptr<Impl::ObserverGuard> capturedWeakGuard = guardShared;
                const bool capturedBackingChange = isBackingChange;
                id<NSObject> token = [center addObserverForName:name
                    object:nsWindow
                    queue:[NSOperationQueue mainQueue]
                    usingBlock:^(NSNotification *note) {
                        (void)note;
                        auto guard = capturedWeakGuard.lock();
                        if (guard == nullptr)
                        {
                            return;
                        }
                        std::lock_guard<std::mutex> lock(guard->mutex);
                        if (!guard->alive || guard->owner == nullptr)
                        {
                            return;
                        }
                        guard->owner->refreshMetricsInternal(false, 0u, 0u, capturedBackingChange);
                    }];
                if (token != nil)
                {
                    mImpl->observerTokens.push_back(token);
                }
            };

            addObserver(NSWindowDidChangeBackingPropertiesNotification, true);
            addObserver(NSWindowDidResizeNotification, false);
            addObserver(NSWindowDidMiniaturizeNotification, false);
            addObserver(NSWindowDidDeminiaturizeNotification, false);

            T3D_LOG_INFO(LOG_TAG_METALRENDERER,
                "CAMetalLayer attached. logical=%ux%u pixel=%ux%u backingScale=%.2f "
                "requestedVsync=%d actualVsync=%d requestedMSAA=%u actualMSAA=%u",
                getLogicalWidth(), getLogicalHeight(), mWidth, mHeight, getBackingScaleFactor(),
                mImpl->requestedVsync ? 1 : 0, mImpl->actualVsync ? 1 : 0,
                mRequestedSampleCount, getEffectiveSampleCount());
        } while (false);

        return ret;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::refreshMetricsInternal(bool hasRequestedSize, uint32_t reqW, uint32_t reqH,
        bool fromBackingNotification)
    {
        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return;
        }

        const bool onMain = ([NSThread isMainThread] == YES);

        uint32_t newPixelW = 0u;
        uint32_t newPixelH = 0u;
        uint32_t newLogicalW = 0u;
        uint32_t newLogicalH = 0u;
        float newScale = 1.0f;
        bool newPaused = false;

        if (onMain)
        {
            NSWindow *nsWindow = mImpl->nsWindow;
            NSView *view = (nsWindow != nil) ? nsWindow.contentView : nil;

            const BOOL miniaturized = (nsWindow != nil && nsWindow.isMiniaturized);
            const NSRect bounds = (view != nil) ? view.bounds : NSZeroRect;
            const CGFloat rawScale = (nsWindow != nil && nsWindow.backingScaleFactor > 0.0)
                ? nsWindow.backingScaleFactor
                : ((mImpl->layer.contentsScale > 0.0) ? mImpl->layer.contentsScale : 1.0);
            newScale = static_cast<float>(rawScale);

            const bool zeroBounds = (bounds.size.width <= 0.0 || bounds.size.height <= 0.0);
            const NSRect viewBacking = (view != nil && !zeroBounds)
                ? [view convertRectToBacking:bounds]
                : NSMakeRect(0.0, 0.0, bounds.size.width * rawScale, bounds.size.height * rawScale);
            const uint32_t viewLogicalW = RoundToPositiveU32(bounds.size.width);
            const uint32_t viewLogicalH = RoundToPositiveU32(bounds.size.height);
            const uint32_t viewPixelW = RoundToPositiveU32(viewBacking.size.width);
            const uint32_t viewPixelH = RoundToPositiveU32(viewBacking.size.height);

            if (!hasRequestedSize)
            {
                if (miniaturized || zeroBounds || viewPixelW == 0u || viewPixelH == 0u)
                {
                    newPaused = true;
                }
                else
                {
                    newLogicalW = viewLogicalW;
                    newLogicalH = viewLogicalH;
                    newPixelW = viewPixelW;
                    newPixelH = viewPixelH;
                    newPaused = false;
                }
            }
            else
            {
                if (reqW == 0u || reqH == 0u || miniaturized || zeroBounds)
                {
                    newPaused = true;
                }
                else
                {
                    uint32_t curPixelW = 0u;
                    uint32_t curPixelH = 0u;
                    {
                        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
                        curPixelW = mImpl->pendingMetrics.pixelWidth;
                        curPixelH = mImpl->pendingMetrics.pixelHeight;
                    }

                    const bool isHiDPI = (rawScale > 1.001);
                    const bool matchesViewLogical = ApproxEqualU32(reqW, viewLogicalW)
                        && ApproxEqualU32(reqH, viewLogicalH);
                    const bool matchesViewPixel = isHiDPI
                        && ApproxEqualU32(reqW, viewPixelW)
                        && ApproxEqualU32(reqH, viewPixelH);
                    const bool matchesCurrentPixel = isHiDPI
                        && curPixelW > 0u && curPixelH > 0u
                        && reqW == curPixelW && reqH == curPixelH
                        && !matchesViewLogical;

                    if (matchesViewPixel || matchesCurrentPixel)
                    {
                        // 已是物理像素的值绝不再乘 backingScaleFactor
                        newPixelW = reqW;
                        newPixelH = reqH;
                        newLogicalW = RoundToPositiveU32(static_cast<CGFloat>(reqW) / rawScale);
                        newLogicalH = RoundToPositiveU32(static_cast<CGFloat>(reqH) / rawScale);
                    }
                    else if (matchesViewLogical)
                    {
                        // 来自窗口事件或按逻辑点传入的当前视图尺寸，直接使用 convertRectToBacking 结果
                        newLogicalW = reqW;
                        newLogicalH = reqH;
                        newPixelW = viewPixelW;
                        newPixelH = viewPixelH;
                    }
                    else
                    {
                        // 程序主动请求的逻辑尺寸，经 convertRectToBacking 换算为物理像素
                        const NSRect customBacking = (view != nil)
                            ? [view convertRectToBacking:NSMakeRect(0.0, 0.0, (CGFloat)reqW, (CGFloat)reqH)]
                            : NSMakeRect(0.0, 0.0, (CGFloat)reqW * rawScale, (CGFloat)reqH * rawScale);
                        newLogicalW = reqW;
                        newLogicalH = reqH;
                        newPixelW = RoundToPositiveU32(customBacking.size.width);
                        newPixelH = RoundToPositiveU32(customBacking.size.height);
                    }
                    newPaused = false;
                }
            }
        }
        else
        {
            // 非主线程仅根据已发布的 scale 计算待切换快照，不触碰 AppKit 对象
            std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
            newScale = (mImpl->pendingMetrics.backingScale > 0.0f) ? mImpl->pendingMetrics.backingScale : 1.0f;
            if (!hasRequestedSize || reqW == 0u || reqH == 0u)
            {
                newPaused = true;
            }
            else
            {
                const bool isHiDPI = (newScale > 1.001f);
                const bool matchesCurPixel = isHiDPI
                    && reqW == mImpl->pendingMetrics.pixelWidth
                    && reqH == mImpl->pendingMetrics.pixelHeight
                    && !(reqW == mImpl->pendingMetrics.logicalWidth && reqH == mImpl->pendingMetrics.logicalHeight);
                if (matchesCurPixel)
                {
                    newPixelW = reqW;
                    newPixelH = reqH;
                    newLogicalW = RoundToPositiveU32(static_cast<CGFloat>(reqW) / newScale);
                    newLogicalH = RoundToPositiveU32(static_cast<CGFloat>(reqH) / newScale);
                }
                else
                {
                    newLogicalW = reqW;
                    newLogicalH = reqH;
                    newPixelW = RoundToPositiveU32(static_cast<CGFloat>(reqW) * newScale);
                    newPixelH = RoundToPositiveU32(static_cast<CGFloat>(reqH) * newScale);
                }
                newPaused = false;
            }
        }

        bool applyLayerNow = false;
        {
            std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
            const Impl::MetricsSnapshot prev = mImpl->pendingMetrics;
            const bool scaleChanged = (prev.generation > 0u)
                && (std::fabs(prev.backingScale - newScale) > 1e-4f);
            const bool changed = (prev.generation == 0u)
                || prev.pixelWidth != newPixelW
                || prev.pixelHeight != newPixelH
                || prev.logicalWidth != newLogicalW
                || prev.logicalHeight != newLogicalH
                || prev.paused != newPaused
                || scaleChanged
                || fromBackingNotification;

            mImpl->pendingMetrics.pixelWidth = newPixelW;
            mImpl->pendingMetrics.pixelHeight = newPixelH;
            mImpl->pendingMetrics.logicalWidth = newLogicalW;
            mImpl->pendingMetrics.logicalHeight = newLogicalH;
            mImpl->pendingMetrics.backingScale = newScale;
            mImpl->pendingMetrics.paused = newPaused;
            if (changed)
            {
                mImpl->pendingMetrics.generation = prev.generation + 1u;
                mImpl->refreshCount++;
            }
            if (fromBackingNotification || scaleChanged)
            {
                mImpl->backingChangeCount++;
            }

            // 帧外（且当前未持有活跃 drawable）可直接同步 CAMetalLayer 与活动快照；
            // 帧录制中途保持 activeMetrics 不变，等待下一帧 beginRender 在安全边界切换
            if (!mImpl->frameActiveHint && mImpl->drawable == nil)
            {
                mImpl->activeMetrics = mImpl->pendingMetrics;
                mWidth = mImpl->activeMetrics.pixelWidth;
                mHeight = mImpl->activeMetrics.pixelHeight;
                applyLayerNow = (onMain && !newPaused && newPixelW > 0u && newPixelH > 0u);
            }
        }

        if (applyLayerNow)
        {
            mImpl->layer.contentsScale = static_cast<CGFloat>(newScale);
            mImpl->layer.drawableSize = CGSizeMake(
                static_cast<CGFloat>(newPixelW), static_cast<CGFloat>(newPixelH));
        }
    }

    //--------------------------------------------------------------------------

    void MetalWindow::refreshBackingMetrics()
    {
        refreshMetricsInternal(false, 0u, 0u, false);
    }

    //--------------------------------------------------------------------------

    bool MetalWindow::commitPendingResizeForFrame(bool &outSizeChanged, bool &outScaleChanged)
    {
        outSizeChanged = false;
        outScaleChanged = false;

        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return false;
        }

        // 若当前在主线程且窗口已暂停（如最小化后等待恢复），帧边界主动复查一次最新 NSWindow 状态
        if ([NSThread isMainThread])
        {
            bool curPaused = false;
            {
                std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
                curPaused = mImpl->pendingMetrics.paused;
            }
            if (curPaused)
            {
                refreshMetricsInternal(false, 0u, 0u, false);
            }
        }

        Impl::MetricsSnapshot target {};
        bool needsLayerUpdate = false;
        {
            std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
            const Impl::MetricsSnapshot prevActive = mImpl->activeMetrics;
            target = mImpl->pendingMetrics;

            if (target.paused || target.pixelWidth == 0u || target.pixelHeight == 0u)
            {
                mImpl->activeMetrics = target;
                mWidth = 0u;
                mHeight = 0u;
                return false;
            }

            const bool hadCommittedFrame = (mImpl->committedFramePixelW > 0u && mImpl->committedFramePixelH > 0u);
            if (hadCommittedFrame)
            {
                outSizeChanged = (mImpl->committedFramePixelW != target.pixelWidth
                    || mImpl->committedFramePixelH != target.pixelHeight);
                outScaleChanged = (std::fabs(mImpl->committedFrameScale - target.backingScale) > 1e-4f);
            }
            needsLayerUpdate = (prevActive.generation != target.generation)
                || (prevActive.pixelWidth != target.pixelWidth)
                || (prevActive.pixelHeight != target.pixelHeight)
                || (std::fabs(prevActive.backingScale - target.backingScale) > 1e-4f)
                || prevActive.paused;

            mImpl->activeMetrics = target;
            mImpl->committedFramePixelW = target.pixelWidth;
            mImpl->committedFramePixelH = target.pixelHeight;
            mImpl->committedFrameScale = target.backingScale;
            mWidth = target.pixelWidth;
            mHeight = target.pixelHeight;
        }

        if (needsLayerUpdate)
        {
            const CGSize targetSize = CGSizeMake(
                static_cast<CGFloat>(target.pixelWidth), static_cast<CGFloat>(target.pixelHeight));
            if (mImpl->layer.contentsScale != static_cast<CGFloat>(target.backingScale))
            {
                mImpl->layer.contentsScale = static_cast<CGFloat>(target.backingScale);
            }
            if (mImpl->layer.drawableSize.width != targetSize.width
                || mImpl->layer.drawableSize.height != targetSize.height)
            {
                mImpl->layer.drawableSize = targetSize;
            }
        }

        return true;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::setFrameActiveHint(bool active)
    {
        if (mImpl == nullptr)
        {
            return;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        mImpl->frameActiveHint = active;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::setVsyncEnabled(bool enabled)
    {
        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return;
        }
        mImpl->requestedVsync = enabled;
        if (@available(macOS 10.13, *))
        {
            mImpl->layer.displaySyncEnabled = enabled ? YES : NO;
            mImpl->actualVsync = (mImpl->layer.displaySyncEnabled == YES);
        }
        else
        {
            mImpl->actualVsync = enabled;
        }
    }

    //--------------------------------------------------------------------------

    bool MetalWindow::isVsyncEnabled() const
    {
        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return false;
        }
        if (@available(macOS 10.13, *))
        {
            return (mImpl->layer.displaySyncEnabled == YES);
        }
        return mImpl->actualVsync;
    }

    //--------------------------------------------------------------------------

    bool MetalWindow::getRequestedVsync() const
    {
        return (mImpl != nullptr) ? mImpl->requestedVsync : false;
    }

    //--------------------------------------------------------------------------

    TResult MetalWindow::swapBuffers()
    {
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    TResult MetalWindow::resize(uint32_t w, uint32_t h)
    {
        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return T3D_ERR_INVALID_POINTER;
        }

        refreshMetricsInternal(true, w, h, false);
        return T3D_OK;
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getNativeObject() const
    {
        return getLayer();
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getLayer() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->layer : nullptr;
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getNSWindow() const
    {
        return (mImpl != nullptr && mImpl->nsWindow != nil)
            ? (__bridge void *)mImpl->nsWindow : nullptr;
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::acquireDrawable()
    {
        if (mImpl == nullptr || mImpl->layer == nil)
        {
            return nullptr;
        }

        if (isPaused())
        {
            mImpl->drawable = nil;
            return nullptr;
        }

        mImpl->drawable = [mImpl->layer nextDrawable];
        if (mImpl->drawable != nil && mImpl->drawable.texture != nil)
        {
            const uint32_t dw = static_cast<uint32_t>(mImpl->drawable.texture.width);
            const uint32_t dh = static_cast<uint32_t>(mImpl->drawable.texture.height);
            std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
            mImpl->activeMetrics.pixelWidth = dw;
            mImpl->activeMetrics.pixelHeight = dh;
            mWidth = dw;
            mHeight = dh;
        }
        return (__bridge void *)mImpl->drawable;
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getDrawable() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->drawable : nullptr;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::releaseDrawable()
    {
        if (mImpl != nullptr)
        {
            mImpl->drawable = nil;
        }
    }

    //--------------------------------------------------------------------------

    uint32_t MetalWindow::getWidth() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->activeMetrics.pixelWidth;
    }

    //--------------------------------------------------------------------------

    uint32_t MetalWindow::getHeight() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->activeMetrics.pixelHeight;
    }

    //--------------------------------------------------------------------------

    uint32_t MetalWindow::getLogicalWidth() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->activeMetrics.logicalWidth;
    }

    //--------------------------------------------------------------------------

    uint32_t MetalWindow::getLogicalHeight() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->activeMetrics.logicalHeight;
    }

    //--------------------------------------------------------------------------

    float MetalWindow::getBackingScaleFactor() const
    {
        if (mImpl == nullptr)
        {
            return 1.0f;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return (mImpl->activeMetrics.backingScale > 0.0f) ? mImpl->activeMetrics.backingScale : 1.0f;
    }

    //--------------------------------------------------------------------------

    uint64_t MetalWindow::getGeometryGeneration() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->pendingMetrics.generation;
    }

    //--------------------------------------------------------------------------

    bool MetalWindow::isPaused() const
    {
        if (mImpl == nullptr)
        {
            return true;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->activeMetrics.paused
            || mImpl->activeMetrics.pixelWidth == 0u
            || mImpl->activeMetrics.pixelHeight == 0u;
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getMsaaColorTexture() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->msaaColorTex : nullptr;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::setMsaaColorTexture(void *tex)
    {
        if (mImpl != nullptr)
        {
            mImpl->msaaColorTex = (tex != nullptr) ? (__bridge id<MTLTexture>)tex : nil;
        }
    }

    //--------------------------------------------------------------------------

    void *MetalWindow::getDepthStencilTexture() const
    {
        return (mImpl != nullptr) ? (__bridge void *)mImpl->depthStencilTex : nullptr;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::setDepthStencilTexture(void *tex)
    {
        if (mImpl != nullptr)
        {
            mImpl->depthStencilTex = (tex != nullptr) ? (__bridge id<MTLTexture>)tex : nil;
        }
    }

    //--------------------------------------------------------------------------

    void MetalWindow::clearOwnedAttachments()
    {
        if (mImpl != nullptr)
        {
            mImpl->msaaColorTex = nil;
            mImpl->depthStencilTex = nil;
            mImpl->colorSyncState = ColorSyncState::kSynced;
        }
    }

    //--------------------------------------------------------------------------

    MetalWindow::ColorSyncState MetalWindow::getColorSyncState() const
    {
        return (mImpl != nullptr) ? mImpl->colorSyncState : ColorSyncState::kSynced;
    }

    //--------------------------------------------------------------------------

    void MetalWindow::setColorSyncState(ColorSyncState state)
    {
        if (mImpl != nullptr)
        {
            mImpl->colorSyncState = state;
        }
    }

    //--------------------------------------------------------------------------

    uint64_t MetalWindow::getRefreshCount() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->refreshCount;
    }

    //--------------------------------------------------------------------------

    uint64_t MetalWindow::getBackingChangeCount() const
    {
        if (mImpl == nullptr)
        {
            return 0u;
        }
        std::lock_guard<std::mutex> lock(mImpl->metricsMutex);
        return mImpl->backingChangeCount;
    }

    //--------------------------------------------------------------------------
}
