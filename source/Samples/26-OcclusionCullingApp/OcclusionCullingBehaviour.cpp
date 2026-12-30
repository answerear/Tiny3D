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


#include "OcclusionCullingBehaviour.h"
#include "Kernel/T3DAgent.h"
#include "Kernel/T3DTime.h"
#include "Render/T3DForwardRenderPipeline.h"
#include "Render/T3DGPUProfiler.h"
#include "Render/T3DOcclusionCuller.h"

#include <algorithm>
#include <cmath>

#define LOG_TAG_APP     "APP"


namespace Tiny3D
{
    namespace
    {
        const uint32_t kBlocks = 8;
        const Real kBlockSize = 40.0f;
        const Real kStreetWidth = 14.0f;
        const Real kPitch = kBlockSize + kStreetWidth;
        const Real kCityOrigin = -0.5f * kPitch * static_cast<Real>(kBlocks);

        Real streetMin(uint32_t i) { return kCityOrigin + kPitch * static_cast<Real>(i); }
        Real streetCenter(uint32_t i) { return streetMin(i) + 0.5f * kStreetWidth; }

        const Real kEyeHeight = 2.2f;
        const Real kLookAhead = 10.0f;
        const Real kCornerSpeed = 2.5f;
        const Real kCornerSlowRadius = 22.0f;
        const Real kLogInterval = 2.0f;
    }

    //--------------------------------------------------------------------------

    OcclusionCullingBehaviour::OcclusionCullingBehaviour(const UUID &uuid)
        : CameraBehaviour(uuid)
    {
    }

    //--------------------------------------------------------------------------

    void OcclusionCullingBehaviour::onAwake()
    {
        mCamera = getGameObject()->getComponent<Camera>();
        buildRoute();
    }

    //--------------------------------------------------------------------------

    void OcclusionCullingBehaviour::onUpdate()
    {
        const Real dtMs = static_cast<Real>(Time::deltaTime());

        if (mCamera != nullptr && mRouteLength > REAL_ZERO)
        {
            const Real dt = std::min(dtMs / 1000.0f, 0.1f);
            mDistance = std::fmod(mDistance + routeSpeed(mDistance) * dt, mRouteLength);
            mEye = routePoint(mDistance) + Vector3(0.0f, kEyeHeight, 0.0f);
            const Vector3 target = routePoint(mDistance + kLookAhead) + Vector3(0.0f, kEyeHeight - 0.2f, 0.0f);
            mCamera->lookAt(mEye, target, Vector3::UP);
        }

        mCpuFrameMs += dtMs;
        mLogFrames++;

        const FrameTimingStats &timing = T3D_AGENT.getFrameTimingStats();
        if (timing.cpuFrameMs > 0.0)
        {
            mExactCpuFrameMs += timing.cpuFrameMs;
            mBeginFrameClearMs += timing.beginFrameClearMs;
            mMainUpdateMs += timing.mainUpdateMs;
            mMainRecordMs += timing.mainRecordMs;
            mWaitRHIMs += timing.waitRHIMs;
            mRHIExecuteMs += timing.rhiExecuteMs;
            mRHICommandCount += timing.rhiCommandCount;
            mTimingFrames++;
        }

        mLogTimer += dtMs / 1000.0f;
        if (mLogTimer >= kLogInterval)
        {
            logStats();
            mLogTimer = 0.0f;
        }
    }

    //--------------------------------------------------------------------------

    void OcclusionCullingBehaviour::onDestroy()
    {
        mCamera = nullptr;
    }

    //--------------------------------------------------------------------------

    void OcclusionCullingBehaviour::buildRoute()
    {
        const uint32_t corners[][2] =
        {
            { 1, 1 }, { 5, 1 }, { 5, 4 }, { 3, 4 }, { 3, 7 }, { 1, 7 },
        };

        mRoute.clear();
        for (const auto &c : corners)
        {
            mRoute.push_back(Vector3(streetCenter(c[0]), 0.0f, streetCenter(c[1])));
        }

        mRouteDistances.clear();
        mRouteLength = 0.0f;
        for (size_t i = 0; i < mRoute.size(); ++i)
        {
            mRouteDistances.push_back(mRouteLength);
            mRouteLength += (mRoute[(i + 1) % mRoute.size()] - mRoute[i]).length();
        }
    }

    //--------------------------------------------------------------------------

    Vector3 OcclusionCullingBehaviour::routePoint(Real distance) const
    {
        Real d = std::fmod(distance, mRouteLength);
        if (d < 0.0f)
        {
            d += mRouteLength;
        }

        for (size_t i = mRoute.size(); i-- > 0;)
        {
            if (d >= mRouteDistances[i])
            {
                const Vector3 &a = mRoute[i];
                const Vector3 &b = mRoute[(i + 1) % mRoute.size()];
                const Real len = (b - a).length();
                const Real t = (len > REAL_ZERO) ? (d - mRouteDistances[i]) / len : 0.0f;
                return a + (b - a) * t;
            }
        }
        return mRoute.front();
    }

    //--------------------------------------------------------------------------

    Real OcclusionCullingBehaviour::routeSpeed(Real distance) const
    {
        Real nearest = mRouteLength;
        for (Real corner : mRouteDistances)
        {
            const Real gap = std::fabs(distance - corner);
            nearest = std::min(nearest, std::min(gap, mRouteLength - gap));
        }

        Real t = std::min(nearest / kCornerSlowRadius, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        const Real cornerSpeed = std::min(kCornerSpeed, mSpeed);
        return cornerSpeed + (mSpeed - cornerSpeed) * t;
    }

    //--------------------------------------------------------------------------

    void OcclusionCullingBehaviour::logStats()
    {
        const double cpuMs = (mLogFrames > 0) ? mCpuFrameMs / static_cast<double>(mLogFrames) : 0.0;
        const double frames = (mLogFrames > 0) ? static_cast<double>(mLogFrames) : 1.0;

        ForwardRenderPipeline *fwd = dynamic_cast<ForwardRenderPipeline *>(T3D_AGENT.getRenderPipeline());
        const OcclusionStats *ocStats = (fwd != nullptr && mCamera != nullptr) ? fwd->getOcclusionStats(mCamera.get()) : nullptr;

        if (ocStats != nullptr && ocStats->testedQueries > 0)
        {
            T3D_LOG_INFO(LOG_TAG_APP,
                "OcclusionCulling : eye (%.0f, %.0f), OC visible %.1f / tested %.1f (H %.1f / OC %.1f of %u objs), "
                "pending %.1f, DrawCalls %u, CPU frame %.2f ms",
                mEye.x(), mEye.z(),
                static_cast<double>(ocStats->visibleQueries) / frames,
                static_cast<double>(ocStats->testedQueries) / frames,
                static_cast<double>(ocStats->hClassObjects) / frames,
                static_cast<double>(ocStats->totalOCObjects) / frames,
                mObjectCount,
                static_cast<double>(ocStats->pendingQueries) / frames,
                (fwd != nullptr) ? fwd->getFrameStats().totalDrawCalls : 0u,
                cpuMs);
        }
        else
        {
            T3D_LOG_INFO(LOG_TAG_APP, "OcclusionCulling : eye (%.0f, %.0f), DrawCalls %u, CPU frame %.2f ms",
                mEye.x(), mEye.z(),
                (fwd != nullptr) ? fwd->getFrameStats().totalDrawCalls : 0u,
                cpuMs);
        }

        if (mTimingFrames > 0)
        {
            const double tf = static_cast<double>(mTimingFrames);
            T3D_LOG_INFO(LOG_TAG_APP,
                "OcclusionCulling :   Threads - CPU %.3f ms (clear %.3f, update %.3f, record %.3f, waitRHI %.3f), "
                "RHI exec %.3f ms (%.0f cmds)",
                mExactCpuFrameMs / tf,
                mBeginFrameClearMs / tf,
                mMainUpdateMs / tf,
                mMainRecordMs / tf,
                mWaitRHIMs / tf,
                mRHIExecuteMs / tf,
                static_cast<double>(mRHICommandCount) / tf);
        }

        GPUProfiler *profiler = (fwd != nullptr) ? fwd->getGPUProfiler() : nullptr;
        if (profiler != nullptr && profiler->isSupported() && profiler->getResolvedFrameIndex() > 0)
        {
            double topLevelSum = 0.0;
            for (const GPUProfiler::Timing &timing : profiler->getTimings())
            {
                if (timing.depth == 0)
                {
                    topLevelSum += timing.milliseconds;
                }
                T3D_LOG_INFO(LOG_TAG_APP, "OcclusionCulling :   GPU %*s%s %.3f ms (x%u)",
                    static_cast<int>(timing.depth * 2), "", timing.name.c_str(), timing.milliseconds, timing.callCount);
            }
            T3D_LOG_INFO(LOG_TAG_APP, "OcclusionCulling :   GPU frame %.3f ms, top-level sections %.3f ms, CPU frame %.2f ms, dropped %llu",
                profiler->getFrameTime(), topLevelSum, cpuMs,
                static_cast<unsigned long long>(profiler->getDroppedFrameCount()));
        }

        if (fwd != nullptr && fwd->isOcclusionCullingValidationEnabled() && ocStats != nullptr)
        {
            const uint64_t checkFrames = ocStats->validationFrames;
            T3D_LOG_INFO(LOG_TAG_APP,
                "OcclusionCulling :   culling check - %llu frames checked, %llu with visible objects culled "
                "(%.2f objects per frame, worst %u objects), %llu minor hits <= %llu samples, "
                "worst %llu samples; since start %llu / %llu frames bad",
                static_cast<unsigned long long>(checkFrames),
                static_cast<unsigned long long>(ocStats->validationBadFrames),
                (checkFrames > 0) ? static_cast<double>(ocStats->validationErrorSum) / static_cast<double>(checkFrames) : 0.0,
                ocStats->validationErrorMax,
                static_cast<unsigned long long>(ocStats->validationMinorHits),
                static_cast<unsigned long long>(OcclusionCuller::kCheckSampleTolerance),
                static_cast<unsigned long long>(ocStats->validationWorstSamples),
                static_cast<unsigned long long>(ocStats->validationTotalBadFrames),
                static_cast<unsigned long long>(ocStats->validationTotalFrames));
        }

        if (fwd != nullptr && mCamera != nullptr)
        {
            fwd->resetOcclusionPeriodicStats(mCamera.get());
        }

        mCpuFrameMs = 0.0;
        mLogFrames = 0;
        mTimingFrames = 0;
        mExactCpuFrameMs = 0.0;
        mBeginFrameClearMs = 0.0;
        mMainUpdateMs = 0.0;
        mMainRecordMs = 0.0;
        mWaitRHIMs = 0.0;
        mRHIExecuteMs = 0.0;
        mRHICommandCount = 0;
    }
}
