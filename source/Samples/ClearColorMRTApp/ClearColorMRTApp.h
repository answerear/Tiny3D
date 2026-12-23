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

#ifndef __CLEAR_COLOR_MRT_APP_H__
#define __CLEAR_COLOR_MRT_APP_H__


#include "../Common/SampleApp.h"

namespace Rml
{
    class ElementDocument;
    class EventListener;
}

namespace Tiny3D
{
    class ClearColorMRTBehaviour;
    class RmlCanvas;
}


/**
 * \brief G-16 per-attachment RGBA clearColor & clearColorRect verification sample
 * \remarks
 *   全标准引擎场景树与多相机 ForwardRenderPipeline 编排（零 RHIContext 直调）：
 *   - OpaqueCamera (order=10) -> mSceneTarget(1x color + 1x shared depth)
 *   - WboitCamera  (order=20) -> mWboitTarget({RGBA16F accum, RGBA8 reveal}, shared depth)，
 *     模式 [1]~[3] 使用 Camera::ClearFlags::kColorOnly 原生清屏，模式 [4] 使用 onPreRender Core 门面 clearColorRect
 *   - GlassAndResolveCamera (order=30) -> mSceneTarget，先画 Geometry 队列全屏 WBOIT Resolve，
 *     再画 Transparent 队列彩色玻璃窗（DualSource/降级）与展柜玻璃（Material::BlendConstant）
 *   - PresentCamera (order=40) -> WindowRT，画全屏 Present 并挂载 RmlCanvas HUD
 *   同时保留第 2 帧 23 项 Core 门面清屏与 GPU 读回自检。
 */
class ClearColorMRTApp : public SampleWindowApp
{
public:
    ClearColorMRTApp();
    ~ClearColorMRTApp() override;

protected:  /// from Tiny3D::Application
    TResult applicationDidFinishLaunching(int32_t argc, char *argv[]) override;

    void onPreRender() override;

    void onRender() override;

    void onPostRender() override;

    void applicationWillTerminate() override;

private:
    struct ClearColorSelfCheck
    {
        bool initialized {false};
        bool enqueued {false};
        bool completed {false};
        uint32_t frameCount {0};

        Tiny3D::RenderTexturePtr rtRGBA8;
        Tiny3D::RenderTexturePtr rtRGBA16F;
        Tiny3D::RenderTexturePtr rtR32U;
        Tiny3D::RenderTexturePtr rtMip;
        Tiny3D::RenderTexturePtr rtDepth;
        Tiny3D::RenderTargetPtr mrtTarget;
        Tiny3D::RenderTargetPtr mip1Target;
        Tiny3D::RenderTargetPtr depthOnlyTarget;

        Tiny3D::ReadbackHandle rbAllRGBA8;
        Tiny3D::ReadbackHandle rbAllRGBA16F;
        Tiny3D::ReadbackHandle rbPerAttach0;
        Tiny3D::ReadbackHandle rbPerAttach1;
        Tiny3D::ReadbackHandle rbPerAttach2;
        Tiny3D::ReadbackHandle rbArray0;
        Tiny3D::ReadbackHandle rbArray1;
        Tiny3D::ReadbackHandle rbArray2;
        Tiny3D::ReadbackHandle rbPartial0;
        Tiny3D::ReadbackHandle rbPartial1;
        Tiny3D::ReadbackHandle rbPartial2;
        Tiny3D::ReadbackHandle rbRectRGBA8;
        Tiny3D::ReadbackHandle rbRectRGBA16F;
        Tiny3D::ReadbackHandle rbRectR32U;
        Tiny3D::ReadbackHandle rbRectMip1;

        bool testedRect {false};
        uint32_t passCount {0};
        uint32_t failCount {0};
        uint32_t skipCount {0};

        void releaseResources();
    };

    bool recreateOffscreenTargets(uint32_t width, uint32_t height);
    void releaseOffscreenTargets();

    void setupUI(Tiny3D::GameObject *cameraObject);
    void ensureHudDocument();
    void attachHudListeners();
    void detachHudListeners();
    void syncHudDisplay(bool force);

    void enqueueClearColorSelfCheck();
    void verifyClearColorSelfCheck();

    Tiny3D::CameraPtr        mOpaqueCamera;
    Tiny3D::CameraPtr        mWboitCamera;
    Tiny3D::CameraPtr        mGlassAndResolveCamera;
    Tiny3D::CameraPtr        mMainCamera;   ///< PresentCamera (order=40, WindowRT + RmlCanvas)

    Tiny3D::RenderTexturePtr mSceneColorTex;
    Tiny3D::RenderTexturePtr mSceneDepthTex;
    Tiny3D::RenderTexturePtr mWboitAccum;
    Tiny3D::RenderTexturePtr mWboitReveal;
    Tiny3D::RenderTargetPtr  mSceneTarget;
    Tiny3D::RenderTargetPtr  mWboitTarget;
    uint32_t                 mOffscreenWidth {0};
    uint32_t                 mOffscreenHeight {0};
    uint32_t                 mOffscreenGen {0};
    bool                     mSceneReady {false};

    Tiny3D::MaterialPtr      mOpaqueMaterial;
    Tiny3D::MaterialPtr      mWboitAccumMaterial;
    Tiny3D::MaterialPtr      mWboitResolveMaterial;
    Tiny3D::MaterialPtr      mWindowMaterial;
    Tiny3D::MaterialPtr      mCaseGlassMaterial;
    Tiny3D::MaterialPtr      mPresentMaterial;
    Tiny3D::MeshPtr          mBarMesh;
    Tiny3D::MeshPtr          mResolveQuadMesh;
    Tiny3D::MeshPtr          mPresentQuadMesh;

    Tiny3D::ClearColorMRTBehaviour *mBehaviour {nullptr};
    Tiny3D::RmlCanvas *mCanvas {nullptr};
    Rml::ElementDocument *mHudDoc {nullptr};
    Rml::EventListener *mModeListeners[4] {nullptr, nullptr, nullptr, nullptr};
    Rml::EventListener *mCycleListener {nullptr};
    Rml::EventListener *mPauseListener {nullptr};
    Rml::EventListener *mToggleHudListener {nullptr};
    Rml::EventListener *mShowHudListener {nullptr};
    bool mHudVisible {true};
    uint32_t mLastHudMode {UINT32_MAX};
    bool mLastHudPaused {false};
    bool mLastHudVisible {true};
    ClearColorSelfCheck mClearCheck;
};


#endif  /*__CLEAR_COLOR_MRT_APP_H__*/
