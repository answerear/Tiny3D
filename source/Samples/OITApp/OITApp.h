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

#ifndef __OIT_APP_H__
#define __OIT_APP_H__


#include "../Common/SampleApp.h"

namespace Rml
{
    class ElementDocument;
    class EventListener;
}

namespace Tiny3D
{
    class OITBehaviour;
    class RmlCanvas;
}


/**
 * \brief Bar counter with a stained glass window behind it and a glass display case at one side
 * \remarks
 *   Exercises blend factors (G-10): the stained glass uses dual source blending for per
 *   channel transmittance, the display case glass fades with the blend constant as the
 *   camera walks up to it; see OITBehaviour. Direct3D11 and OpenGL 4 only.
 */
class OITApp : public SampleWindowApp
{
public:
    OITApp();
    ~OITApp() override;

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

    void setupUI(Tiny3D::GameObject *cameraObject);
    void ensureHudDocument();
    void attachHudListeners();
    void detachHudListeners();
    void syncHudDisplay(bool force);

    void enqueueClearColorSelfCheck();
    void verifyClearColorSelfCheck();

    Tiny3D::CameraPtr mMainCamera;
    Tiny3D::OITBehaviour *mBehaviour {nullptr};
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


#endif  /*__OIT_APP_H__*/
