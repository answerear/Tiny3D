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


#include "ClearColorMRTBehaviour.h"

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        const SampleBarScene::TourWaypoint kPath[] =
        {
            { { -6.5f, 1.7f, -4.5f }, { -1.0f, 1.6f, 3.0f } },
            { { -2.5f, 1.6f, -2.5f }, { 0.0f, 1.9f, 4.5f } },
            { { 0.5f, 1.5f, -1.0f }, { 0.0f, 2.1f, 4.5f } },
            { { 3.0f, 1.6f, -2.0f }, { 6.3f, 1.4f, 0.0f } },
            { { 4.6f, 1.5f, -1.4f }, { 6.3f, 1.4f, 0.0f } },
            { { 5.2f, 1.45f, -1.05f }, { 6.3f, 1.3f, 0.0f } },
            { { 4.0f, 1.7f, -3.5f }, { 4.0f, 1.4f, 2.0f } },
            { { -1.0f, 1.8f, -4.5f }, { -2.0f, 1.6f, 3.0f } },
        };
        const uint32_t kPathCount = sizeof(kPath) / sizeof(kPath[0]);
        const Real kSegmentTime = 4.5f;

        const char *bottleClearModeName(ClearColorMRTBehaviour::BottleClearMode mode)
        {
            switch (mode)
            {
            case ClearColorMRTBehaviour::BottleClearMode::kNormalMRT:
                return "1: Normal G-16 MRT Clear [RT0=(0,0,0,0) alpha=0, RT1=(1,1,1,1)]";
            case ClearColorMRTBehaviour::BottleClearMode::kBugAlphaOne:
                return "2: Bug Compare - Alpha Hardcoded to 1 [RT0=(0,0,0,1) -> bottles turn dark]";
            case ClearColorMRTBehaviour::BottleClearMode::kBugUniformZero:
                return "3: Bug Compare - Uniform Clear(0) [RT1 reveal=0 -> background turns black]";
            case ClearColorMRTBehaviour::BottleClearMode::kClearRectWindow:
                return "4: Live G-16 clearColorRect [clears projected bottle rect inside purple tint]";
            default:
                return "Unknown";
            }
        }
    }

    //--------------------------------------------------------------------------

    ClearColorMRTBehaviour::ClearColorMRTBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::setCameras(const CameraPtr &opaqueCamera,
        const CameraPtr &wboitCamera,
        const CameraPtr &glassAndResolveCamera)
    {
        mOpaqueCamera = opaqueCamera;
        mWboitCamera = wboitCamera;
        mGlassAndResolveCamera = glassAndResolveCamera;
        applyWboitClearMode();
        syncCameraPose();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::setSupportsClearRect(bool supported)
    {
        mSupportsClearRect = supported;
        if (mBottleClearMode == BottleClearMode::kClearRectWindow && !mSupportsClearRect)
        {
            mBottleClearMode = BottleClearMode::kNormalMRT;
            applyWboitClearMode();
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::setBottleClearMode(BottleClearMode mode)
    {
        if (mode == BottleClearMode::kClearRectWindow && !mSupportsClearRect)
        {
            T3D_LOG_WARNING(LOG_TAG_APP,
                "ClearColorMRT : supportsClearColorRect is false on this backend, keeping mode %s.",
                bottleClearModeName(mBottleClearMode));
            return;
        }
        mBottleClearMode = mode;
        applyWboitClearMode();
        T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : G-16 bottle WBOIT mode -> %s", bottleClearModeName(mBottleClearMode));
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::cycleBottleClearMode()
    {
        const uint32_t count = static_cast<uint32_t>(mSupportsClearRect
            ? BottleClearMode::kCount : BottleClearMode::kClearRectWindow);
        const uint32_t next = (static_cast<uint32_t>(mBottleClearMode) + 1u) % count;
        setBottleClearMode(static_cast<BottleClearMode>(next));
    }

    void ClearColorMRTBehaviour::togglePause()
    {
        setPaused(!isPaused());
        T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : camera tour %s", mPaused ? "PAUSED" : "RESUMED");
    }

    void ClearColorMRTBehaviour::applyWboitClearMode()
    {
        if (mWboitCamera == nullptr)
        {
            return;
        }

        switch (mBottleClearMode)
        {
        case BottleClearMode::kNormalMRT:
            mWboitCamera->setClearFlags(Camera::ClearFlags::kColorOnly);
            mWboitCamera->setAttachmentClearColors({
                ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f),
                ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
            });
            break;

        case BottleClearMode::kBugAlphaOne:
            mWboitCamera->setClearFlags(Camera::ClearFlags::kColorOnly);
            mWboitCamera->setAttachmentClearColors({
                ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f),
                ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
            });
            break;

        case BottleClearMode::kBugUniformZero:
            // 必须先清空按附件清屏数组，确保 ForwardRenderPipeline 走整目标统一 ClearColor(0) 分支
            mWboitCamera->setClearFlags(Camera::ClearFlags::kColorOnly);
            mWboitCamera->clearAttachmentClearColors();
            mWboitCamera->setClearColor(ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f));
            break;

        case BottleClearMode::kClearRectWindow:
            // 交由 WboitCamera 的 onPreRender() 回调在 beginPass() 前调用 RenderTarget::clearColor + clearColorRect
            mWboitCamera->setClearFlags(Camera::ClearFlags::kNothing);
            mWboitCamera->clearAttachmentClearColors();
            break;

        default:
            break;
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::syncCameraPose()
    {
        if (mOpaqueCamera != nullptr)
        {
            mOpaqueCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }
        if (mWboitCamera != nullptr)
        {
            mWboitCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }
        if (mGlassAndResolveCamera != nullptr)
        {
            mGlassAndResolveCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onAwake()
    {
        if (mWboitCamera == nullptr && getGameObject() != nullptr)
        {
            mWboitCamera = getGameObject()->getComponent<Camera>();
        }
        applyWboitClearMode();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onUpdate()
    {
        if (Input::getInstancePtr() != nullptr)
        {
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_1) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_1))
            {
                setBottleClearMode(BottleClearMode::kNormalMRT);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_2) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_2))
            {
                setBottleClearMode(BottleClearMode::kBugAlphaOne);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_3) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_3))
            {
                setBottleClearMode(BottleClearMode::kBugUniformZero);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_4) || T3D_INPUT.getKeyDown(APP_SCANCODE_KP_4))
            {
                setBottleClearMode(BottleClearMode::kClearRectWindow);
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_G))
            {
                cycleBottleClearMode();
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_P))
            {
                togglePause();
            }
        }

        if (!mPaused)
        {
            const Real dt = std::min(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
            mElapsed += dt;
        }

        SampleBarScene::evaluateTour(kPath, kPathCount, kSegmentTime, mElapsed, mEye, mLookAt);
        syncCameraPose();

        const Real opacity = SampleBarScene::computeCaseGlassOpacity(mEye);
        if (mCaseGlassMaterial != nullptr)
        {
            mCaseGlassMaterial->setBlendConstant(ColorRGBA(opacity, opacity, opacity, opacity));
        }

        if (mElapsed >= mNextLog)
        {
            mNextLog = mElapsed + 2.0f;
            T3D_LOG_INFO(LOG_TAG_APP, "ClearColorMRT : t = %.1f s, mode = %u, case glass blend constant %.3f",
                mElapsed, static_cast<uint32_t>(mBottleClearMode) + 1u, opacity);
        }
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onDestroy()
    {
        mCaseGlassMaterial = nullptr;
        mWboitTarget = nullptr;
        mGlassAndResolveCamera = nullptr;
        mWboitCamera = nullptr;
        mOpaqueCamera = nullptr;
        mBottleBounds.clear();
    }

    //--------------------------------------------------------------------------

    void ClearColorMRTBehaviour::onPreRender(RHIContext *ctx)
    {
        (void)ctx;

        if (mBottleClearMode != BottleClearMode::kClearRectWindow
            || mWboitTarget == nullptr
            || mWboitCamera == nullptr)
        {
            return;
        }

        uint32_t width = 0;
        uint32_t height = 0;
        if (!mWboitTarget->getAttachmentSize(width, height) || width == 0 || height == 0)
        {
            return;
        }

        const ColorArray haze =
        {
            ColorRGBA(0.32f, 0.08f, 0.42f, 0.85f),
            ColorRGBA(0.58f, 0.58f, 0.58f, 1.0f),
        };
        mWboitTarget->clearColor(haze);

        const Matrix4 viewProj = mWboitCamera->getProjectionMatrix() * mWboitCamera->getViewMatrix();
        const ClearRect rect = computeBottlesScreenRect(viewProj, width, height);
        if (!rect.isEmpty())
        {
            mWboitTarget->clearColorRect(0, ColorRGBA(0.0f, 0.0f, 0.0f, 0.0f), rect);
            mWboitTarget->clearColorRect(1, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), rect);
        }
    }

    //--------------------------------------------------------------------------

    ClearRect ClearColorMRTBehaviour::computeBottlesScreenRect(const Matrix4 &viewProj,
        uint32_t width, uint32_t height) const
    {
        if (width == 0 || height == 0 || mBottleBounds.empty())
        {
            return ClearRect{ 0, 0, 0, 0 };
        }

        const float w = static_cast<float>(width);
        const float h = static_cast<float>(height);
        float minX = w;
        float minY = h;
        float maxX = 0.0f;
        float maxY = 0.0f;
        bool anyVisible = false;

        for (const BottleBounds &b : mBottleBounds)
        {
            float bMinX = w;
            float bMinY = h;
            float bMaxX = 0.0f;
            float bMaxY = 0.0f;
            bool bottleFront = false;

            for (int c = 0; c < 8; ++c)
            {
                const Real px = (c & 1) ? b.maxPt.x() : b.minPt.x();
                const Real py = (c & 2) ? b.maxPt.y() : b.minPt.y();
                const Real pz = (c & 4) ? b.maxPt.z() : b.minPt.z();
                const Vector4 clip = viewProj * Vector4(px, py, pz, 1.0f);
                if (clip.w() <= 0.1f)
                {
                    continue;
                }
                const float ndcX = static_cast<float>(clip.x() / clip.w());
                const float ndcY = static_cast<float>(clip.y() / clip.w());
                const float sx = (ndcX * 0.5f + 0.5f) * w;
                const float sy = (0.5f - ndcY * 0.5f) * h;
                bMinX = std::min(bMinX, sx);
                bMinY = std::min(bMinY, sy);
                bMaxX = std::max(bMaxX, sx);
                bMaxY = std::max(bMaxY, sy);
                bottleFront = true;
            }

            if (!bottleFront || bMaxX <= 0.0f || bMinX >= w || bMaxY <= 0.0f || bMinY >= h)
            {
                continue;
            }

            minX = std::min(minX, bMinX);
            minY = std::min(minY, bMinY);
            maxX = std::max(maxX, bMaxX);
            maxY = std::max(maxY, bMaxY);
            anyVisible = true;
        }

        if (!anyVisible)
        {
            return ClearRect{ 0, 0, 0, 0 };
        }

        constexpr float kPad = 14.0f;
        const int32_t x0 = std::max(0, static_cast<int32_t>(std::floor(minX - kPad)));
        const int32_t y0 = std::max(0, static_cast<int32_t>(std::floor(minY - kPad)));
        const int32_t x1 = std::min(static_cast<int32_t>(width), static_cast<int32_t>(std::ceil(maxX + kPad)));
        const int32_t y1 = std::min(static_cast<int32_t>(height), static_cast<int32_t>(std::ceil(maxY + kPad)));
        if (x1 <= x0 || y1 <= y0)
        {
            return ClearRect{ 0, 0, 0, 0 };
        }
        return ClearRect{ x0, y0, static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) };
    }

    //--------------------------------------------------------------------------

    ClearColorMRTHudBehaviour::ClearColorMRTHudBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    ClearColorMRTHudBehaviour::~ClearColorMRTHudBehaviour()
    {
        stopUI();
    }

    TResult ClearColorMRTHudBehaviour::startUI(const UICanvas &canvas,
        const ClearColorMRTBehaviourPtr &scene, bool visible)
    {
        mCanvas = canvas;
        mScene = scene;
        mReady = sceneReady();
        mMode = mReady ? static_cast<int32_t>(mScene->getBottleClearMode()) : 0;
        mPaused = mReady && mScene->isPaused();
        mVisible = visible;
        TResult rc = mCanvas.bindModel("mrt", UIState {
            {"mode", mMode}, {"paused", mPaused}, {"visible", mVisible}, {"scene_ready", mReady}
        });

        // 同一批次内每次点击都读取控制器实际接受的状态，包括不支持矩形清屏的情况。
        const auto sceneAction = [this](auto change) {
            return [this, change]() {
                if (sceneReady())
                {
                    change(*mScene);
                }
                syncSceneState();
            };
        };
        using Mode = ClearColorMRTBehaviour::BottleClearMode;
        const char *names[] = {"mode_normal", "mode_alpha_one", "mode_uniform_zero", "mode_clear_rect"};
        for (uint32_t i = 0; i < 4 && T3D_SUCCEEDED(rc); ++i)
        {
            rc = mCanvas.onAction(names[i], sceneAction([mode = static_cast<Mode>(i)](auto &controller) {
                controller.setBottleClearMode(mode);
            }), mModes[i]);
        }
        if (T3D_SUCCEEDED(rc))
        {
            rc = mCanvas.onAction("cycle_mode", sceneAction([](auto &c) { c.cycleBottleClearMode(); }), mCycle);
        }
        if (T3D_SUCCEEDED(rc))
        {
            rc = mCanvas.onAction("toggle_pause", sceneAction([](auto &c) { c.togglePause(); }), mPause);
        }
        if (T3D_SUCCEEDED(rc))
        {
            rc = mCanvas.onAction("hide_hud", [this]() { setVisible(false); }, mHide);
        }
        if (T3D_SUCCEEDED(rc))
        {
            rc = mCanvas.onAction("show_hud", [this]() { setVisible(true); }, mShow);
        }
        if (T3D_SUCCEEDED(rc))
        {
            rc = mCanvas.loadDocument("assets/samples/ui/clear_color_mrt.rml");
        }
        return rc;
    }

    void ClearColorMRTHudBehaviour::stopUI()
    {
        for (auto &mode : mModes)
        {
            mode.disconnect();
        }
        mCycle.disconnect();
        mPause.disconnect();
        mHide.disconnect();
        mShow.disconnect();
        mCanvas.close();
        mScene = nullptr;
    }

    void ClearColorMRTHudBehaviour::onDestroy()
    {
        stopUI();
    }

    bool ClearColorMRTHudBehaviour::sceneReady() const
    {
        return mScene != nullptr && mScene->isActiveAndEnabled();
    }

    void ClearColorMRTHudBehaviour::syncSceneState()
    {
        const bool ready = sceneReady();
        const int32_t mode = ready ? static_cast<int32_t>(mScene->getBottleClearMode()) : 0;
        const bool paused = ready && mScene->isPaused();
        if ((mReady != ready && T3D_FAILED(mCanvas.setValue("scene_ready", ready)))
            || (mMode != mode && T3D_FAILED(mCanvas.setValue("mode", mode)))
            || (mPaused != paused && T3D_FAILED(mCanvas.setValue("paused", paused))))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ClearColorMRT HUD could not update scene state.");
            stopUI();
            return;
        }
        mReady = ready;
        mMode = mode;
        mPaused = paused;
    }

    void ClearColorMRTHudBehaviour::setVisible(bool visible)
    {
        if (T3D_FAILED(mCanvas.setValue("visible", visible)))
        {
            T3D_LOG_WARNING(LOG_TAG_APP, "ClearColorMRT HUD could not update visibility.");
            stopUI();
            return;
        }
        mVisible = visible;
    }

    void ClearColorMRTHudBehaviour::onLateUpdate()
    {
        if (!mCanvas.valid())
        {
            return;
        }
        syncSceneState();
        if (mCanvas.valid() && Input::getInstancePtr() != nullptr && T3D_INPUT.getKeyDown(APP_SCANCODE_H))
        {
            setVisible(!mVisible);
        }
    }
}
