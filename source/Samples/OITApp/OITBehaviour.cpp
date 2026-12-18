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


#include "OITBehaviour.h"
#include "Input/T3DInput.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DGameObject.h"
#include "Kernel/T3DTime.h"

#include <algorithm>
#include <cmath>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        Real saturate(Real v)
        {
            return std::min(std::max(v, 0.0f), 1.0f);
        }

        Real smoothstep(Real e0, Real e1, Real x)
        {
            const Real t = saturate((x - e0) / (e1 - e0));
            return t * t * (3.0f - 2.0f * t);
        }

        Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3, Real t)
        {
            const Real t2 = t * t;
            const Real t3 = t2 * t;
            return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
                + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
        }

        const Vector3 kCaseCenter(6.3f, 1.55f, 0.0f);
        const Real kCaseGlassAlpha = 0.5f;
        const Real kCaseFadeNear = 1.7f;
        const Real kCaseFadeFar = 3.0f;

        /// 位于旋转托盘正前方（z = 1.08）的前景护栏玻璃，用于可视化验证 A-前 在 OIT Resolve 之后绘制
        const Vector3 kFrontPaneCenter(-0.9f, 1.35f, 1.08f);
        const Real kFrontPaneMinAlpha = 0.14f;
        const Real kFrontPaneMaxAlpha = 0.36f;

        const Real kTraySpeed = 0.5f; // rad/s

        struct Waypoint
        {
            Vector3 eye;
            Vector3 lookAt;
        };

        const Waypoint kPath[] =
        {
            { { -6.5f, 1.7f, -4.5f }, { -1.0f, 1.6f, 3.0f } },      // 酒吧全景：彩色窗(A-后) + 旋转杯具(B) + 前景护栏玻璃(A-前)
            { { -1.9f, 1.55f, -0.15f }, { -0.9f, 1.30f, 1.6f } },   // 透过前景 BlendConstant 玻璃观察旋转托盘 PPLL OIT 杯具
            { { -2.5f, 1.6f, -2.5f }, { 0.0f, 1.9f, 4.5f } },       // 走向彩色玻璃窗
            { { 0.5f, 1.5f, -1.0f }, { 0.0f, 2.1f, 4.5f } },        // 双源混合彩色玻璃窗特写
            { { 3.0f, 1.6f, -2.0f }, { 6.3f, 1.4f, 0.0f } },        // 远望展柜玻璃
            { { 4.6f, 1.5f, -1.4f }, { 6.3f, 1.4f, 0.0f } },        // 靠近展柜（BlendConstant 淡出）
            { { 5.2f, 1.45f, -1.05f }, { 6.3f, 1.3f, 0.0f } },      // 展柜近景（玻璃几乎全透明）
            { { 4.0f, 1.7f, -3.5f }, { 4.0f, 1.4f, 2.0f } },        // 离开展柜（BlendConstant 恢复）
            { { -1.0f, 1.8f, -4.5f }, { -2.0f, 1.6f, 3.0f } },
        };
        const uint32_t kPathCount = sizeof(kPath) / sizeof(kPath[0]);
        const Real kSegmentTime = 4.5f;
    }

    //--------------------------------------------------------------------------

    OITBehaviour::OITBehaviour(const UUID &uuid)
        : Behaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onAwake()
    {
        if (getGameObject() != nullptr)
        {
            mCamera = getGameObject()->getComponent<Camera>();
        }
    }

    //--------------------------------------------------------------------------

    void OITBehaviour::onUpdate()
    {
        if (Input::getInstancePtr() != nullptr)
        {
            if (T3D_INPUT.getKeyDown(APP_SCANCODE_O) && mCamera != nullptr)
            {
                const TransparentMode nextMode =
                    (mCamera->getTransparentMode() == TransparentMode::kOITLinkedList)
                    ? TransparentMode::kSortedAlpha
                    : TransparentMode::kOITLinkedList;
                mCamera->setTransparentMode(nextMode);
                T3D_LOG_INFO(LOG_TAG_APP, "OITApp : Camera TransparentMode -> %s",
                    nextMode == TransparentMode::kOITLinkedList ? "kOITLinkedList (PPLL OIT)" : "kSortedAlpha");
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_P))
            {
                mPaused = !mPaused;
                T3D_LOG_INFO(LOG_TAG_APP, "OITApp : tour & tray %s", mPaused ? "PAUSED" : "RESUMED");
            }
            else if (T3D_INPUT.getKeyDown(APP_SCANCODE_B))
            {
                bool &batch = T3D_AGENT.getSettings().renderSettings.enableDynamicBatch;
                batch = !batch;
                T3D_LOG_INFO(LOG_TAG_APP, "OITApp : renderSettings.enableDynamicBatch -> %s", batch ? "ON" : "OFF");
            }
        }

        if (!mPaused)
        {
            const Real dt = std::min(static_cast<Real>(Time::deltaTime()) / 1000.0f, 0.1f);
            mElapsed += dt;
        }

        const Real u = std::fmod(mElapsed / kSegmentTime, static_cast<Real>(kPathCount));
        const uint32_t i = static_cast<uint32_t>(u);
        const Real f = u - static_cast<Real>(i);
        const Waypoint &w0 = kPath[(i + kPathCount - 1) % kPathCount];
        const Waypoint &w1 = kPath[i % kPathCount];
        const Waypoint &w2 = kPath[(i + 1) % kPathCount];
        const Waypoint &w3 = kPath[(i + 2) % kPathCount];
        mEye = catmullRom(w0.eye, w1.eye, w2.eye, w3.eye, f);
        mLookAt = catmullRom(w0.lookAt, w1.lookAt, w2.lookAt, w3.lookAt, f);

        if (mCamera != nullptr)
        {
            mCamera->lookAt(mEye, mLookAt, Vector3::UP);
        }

        const Real angle = mElapsed * kTraySpeed;
        if (mTrayTransform != nullptr)
        {
            mTrayTransform->setOrientation(Radian(angle), Vector3::UP);
        }

        const Real caseDist = (mEye - kCaseCenter).length();
        const Real caseOpacity = kCaseGlassAlpha * smoothstep(kCaseFadeNear, kCaseFadeFar, caseDist);
        if (mCaseGlassMaterial != nullptr)
        {
            mCaseGlassMaterial->setBlendConstant(ColorRGBA(caseOpacity, caseOpacity, caseOpacity, caseOpacity));
        }

        const Real frontDist = (mEye - kFrontPaneCenter).length();
        const Real frontOpacity = kFrontPaneMinAlpha
            + (kFrontPaneMaxAlpha - kFrontPaneMinAlpha) * smoothstep(1.2f, 3.5f, frontDist);
        if (mFrontPaneMaterial != nullptr)
        {
            mFrontPaneMaterial->setBlendConstant(ColorRGBA(frontOpacity, frontOpacity, frontOpacity, frontOpacity));
        }

        if (mElapsed >= mNextLog)
        {
            mNextLog = mElapsed + 2.0f;
            const char *modeName = (mCamera != nullptr && mCamera->getTransparentMode() == TransparentMode::kOITLinkedList)
                ? "kOITLinkedList" : "kSortedAlpha";
            T3D_LOG_INFO(LOG_TAG_APP,
                "OITApp : t=%.1fs, mode=%s, caseBlendConst=%.3f, frontPaneBlendConst=%.3f, tray=%.0f deg",
                mElapsed, modeName, caseOpacity, frontOpacity, std::fmod(angle * 180.0f / Math::PI, 360.0f));
        }
    }
}
