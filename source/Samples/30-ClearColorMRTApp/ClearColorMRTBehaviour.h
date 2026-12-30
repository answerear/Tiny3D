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

#ifndef __CLEAR_COLOR_MRT_BEHAVIOUR_H__
#define __CLEAR_COLOR_MRT_BEHAVIOUR_H__


#include <Tiny3D.h>
#include "../Common/BarSceneGeometry.h"


namespace Tiny3D
{
    /**
     * \brief G-16 双附件 MRT WBOIT 酒吧场景巡游与清屏模式控制器（零 RHIContext 直调）
     * \remarks
     *   挂载在 WboitCamera 所属 GameObject 上：
     *   - onUpdate() 驱动 Catmull-Rom 巡游、三台离屏相机位姿同步、展柜玻璃 Material::setBlendConstant()
     *     动态淡出以及快捷键 [1]/[2]/[3]/[4]/[G]/[P]；
     *   - 模式 [1]~[3] 直接配置 WboitCamera::setClearFlags(kColorOnly) + setAttachmentClearColors() / setClearColor()，
     *     由 ForwardRenderPipeline 原生热路径驱动清屏且保留共享深度；
     *   - 模式 [4] 将 WboitCamera 设为 ClearFlags::kNothing，并在 onPreRender() 中通过 Core 门面
     *     RenderTarget::clearColor() / clearColorRect() 清除 51 只酒瓶的屏幕包围矩形。
     */
    TCLASS()
    class ClearColorMRTBehaviour : public CameraBehaviour
    {
        TRTTI_ENABLE(CameraBehaviour)
        TRTTI_FRIEND

    public:
        enum class BottleClearMode : uint32_t
        {
            kNormalMRT = 0,
            kBugAlphaOne,
            kBugUniformZero,
            kClearRectWindow,
            kCount
        };

        ~ClearColorMRTBehaviour() override = default;

        void setCameras(const CameraPtr &opaqueCamera,
            const CameraPtr &wboitCamera,
            const CameraPtr &glassAndResolveCamera);
        void setWboitTarget(const RenderTargetPtr &wboitTarget) { mWboitTarget = wboitTarget; }
        void setCaseGlassMaterial(Material *material) { mCaseGlassMaterial = material; }
        void setBottleBounds(TArray<SampleBarScene::BottleBounds> bounds) { mBottleBounds = std::move(bounds); }
        void setSupportsClearRect(bool supported);

        void setBottleClearMode(BottleClearMode mode);
        void cycleBottleClearMode();
        BottleClearMode getBottleClearMode() const { return mBottleClearMode; }
        void setPaused(bool paused) { mPaused = paused; }
        void togglePause();
        bool isPaused() const { return mPaused; }

    protected:
        ClearColorMRTBehaviour() = default;
        explicit ClearColorMRTBehaviour(const UUID &uuid);

        void onAwake() override;
        void onUpdate() override;
        void onDestroy() override;
        void onPreRender(RHIContext *ctx) override;

    private:
        using BottleBounds = SampleBarScene::BottleBounds;

        void applyWboitClearMode();
        void syncCameraPose();
        ClearRect computeBottlesScreenRect(const Matrix4 &viewProj, uint32_t width, uint32_t height) const;

        CameraPtr       mOpaqueCamera {nullptr};
        CameraPtr       mWboitCamera {nullptr};
        CameraPtr       mGlassAndResolveCamera {nullptr};
        RenderTargetPtr mWboitTarget {nullptr};
        Material        *mCaseGlassMaterial {nullptr};
        TArray<BottleBounds> mBottleBounds;

        bool            mSupportsClearRect {false};
        BottleClearMode mBottleClearMode {BottleClearMode::kNormalMRT};
        bool            mPaused {false};

        Real    mElapsed {0.0f};
        Real    mNextLog {0.0f};
        Vector3 mEye {-6.5f, 1.7f, -4.5f};
        Vector3 mLookAt {-1.0f, 1.6f, 3.0f};
    };

    T3D_DECLARE_SMART_PTR(ClearColorMRTBehaviour);

    /// 挂在 PresentCamera 上，即使没有离屏场景，也能显示自检提示并响应 H。
    TCLASS()
    class ClearColorMRTHudBehaviour : public Behaviour
    {
        TRTTI_ENABLE(Behaviour)
        TRTTI_FRIEND

    public:
        ~ClearColorMRTHudBehaviour() override;
        TResult startUI(const UICanvas &canvas, const ClearColorMRTBehaviourPtr &scene, bool visible);
        void stopUI();

    protected:
        ClearColorMRTHudBehaviour() = default;
        explicit ClearColorMRTHudBehaviour(const UUID &uuid);
        void onLateUpdate() override;
        void onDestroy() override;

    private:
        bool sceneReady() const;
        void syncSceneState();
        void setVisible(bool visible);

        ClearColorMRTBehaviourPtr mScene;
        UICanvas mCanvas;
        UIConnection mModes[4];
        UIConnection mCycle, mPause, mHide, mShow;
        int32_t mMode {0};
        bool mPaused {false};
        bool mVisible {true};
        bool mReady {false};
    };

    T3D_DECLARE_SMART_PTR(ClearColorMRTHudBehaviour);
}


#endif  /*__CLEAR_COLOR_MRT_BEHAVIOUR_H__*/
